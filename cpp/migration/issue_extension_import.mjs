import { readFile } from "node:fs/promises";
import { tables, extensionParams } from "./issue_extension_rows.mjs";

export async function importIssueExtensions(source, client) {
  const report = {};
  if (client) await client.query("BEGIN");
  try {
    if (client) await client.query(await readFile(new URL("../sql/issue_extensions.sql", import.meta.url), "utf8"));
    for (const table of tables) {
      const counts = { present: source.has(table.name), read: 0, inserted: 0, existing: 0 };
      report[table.name] = counts;
      if (!counts.present) continue;
      const placeholders = table.columns.map((_, index) => "$" + (index + 1)).join(", ");
      const insert = "INSERT INTO " + table.name + " (" + table.columns.join(", ") + ") VALUES ("
        + placeholders + ") ON CONFLICT DO NOTHING";
      for (const row of source.rows(table)) {
        let values;
        try {
          values = extensionParams(table, row);
        } catch {
          throw new Error("Invalid SQLite data at " + table.name + " row " + (counts.read + 1));
        }
        counts.read++;
        if (!client) continue;
        const result = await client.query(insert, values);
        counts.inserted += result.rowCount;
        counts.existing += 1 - result.rowCount;
      }
    }
    if (client) await client.query("COMMIT");
    return report;
  } catch (error) {
    if (client) await client.query("ROLLBACK").catch(() => {
      // The caller closes this connection before propagating the original failure.
    });
    throw error;
  }
}
