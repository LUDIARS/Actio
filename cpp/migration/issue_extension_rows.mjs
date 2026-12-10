import { DatabaseSync } from "node:sqlite";

export const tables = [
  { name: "issue_links", columns: ["id", "from_type", "from_id", "to_type", "to_id", "link_type", "created_by", "created_at"] },
  { name: "comments", columns: ["id", "target_type", "target_id", "author_id", "body", "reply_to", "created_at", "updated_at"] },
  { name: "custom_field_values", columns: ["id", "module_id", "field_id", "target_type", "target_id", "value", "updated_at"] },
];

export function openIssueExtensionRows(path) {
  const db = new DatabaseSync(path, { readOnly: true });
  try {
    db.exec("BEGIN");
    // Establish the SQLite snapshot before beginning any destination changes.
    const existing = new Set(db.prepare("SELECT name FROM sqlite_schema WHERE type = 'table'").all().map((row) => row.name));
    return {
      has: (name) => existing.has(name),
      rows: ({ name, columns }) => db.prepare(
        'SELECT ' + columns.join(", ") + ' FROM ' + name + ' ORDER BY id',
      ).iterate(),
      close: () => db.close(),
    };
  } catch (error) {
    db.close();
    throw error;
  }
}

function utcTimestamp(seconds) {
  if (!Number.isSafeInteger(seconds)) throw new Error("invalid SQLite timestamp");
  const value = new Date(seconds * 1000);
  if (!Number.isFinite(value.getTime())) throw new Error("SQLite timestamp out of range");
  // Destination uses UTC timestamp without time zone. Keep this independent of the client time zone.
  return value.toISOString().slice(0, -1);
}

export function extensionParams(table, row) {
  return table.columns.map((column) => {
    const value = row[column];
    if (column === "created_at" || column === "updated_at") return utcTimestamp(value);
    if (column === "value" && value !== null) {
      if (typeof value !== "string") throw new Error("invalid SQLite custom field JSON");
      JSON.parse(value);
    }
    if (typeof value === "string" && value.includes("\0")) throw new Error("SQLite text contains U+0000");
    return value;
  });
}
