import { openIssueExtensionRows } from "./migration/issue_extension_rows.mjs";
import { importIssueExtensions } from "./migration/issue_extension_import.mjs";

async function main([path, mode, ...extra]) {
  if (!path || path.startsWith("--") || (mode && mode !== "--apply") || extra.length) {
    throw new Error("Usage: node cpp/migrate-issue-extensions.mjs <sqlite-backup> [--apply]");
  }
  const database = process.env.DATABASE_URL;
  if (mode === "--apply" && !database) throw new Error("DATABASE_URL is required with --apply");

  let client;
  const source = openIssueExtensionRows(path);
  try {
    if (mode === "--apply") {
      const { default: pg } = await import("pg");
      client = new pg.Client({ connectionString: database, connectionTimeoutMillis: 10_000 });
      client.on("error", () => {
        // In-flight queries report the failure directly. Avoid logging driver details or credentials.
        process.exitCode = 1;
      });
      await client.connect();
    }
    const report = await importIssueExtensions(source, client);
    console.log(JSON.stringify({ mode: client ? "apply" : "dry-run", tables: report }));
  } finally {
    try {
      if (client) await client.end();
    } finally {
      source.close();
    }
  }
}

try {
  await main(process.argv.slice(2));
} catch (error) {
  if (error instanceof Error && /^(Usage:|DATABASE_URL is required|Invalid SQLite data at )/.test(error.message)) {
    console.error(error.message);
  } else {
    console.error("Issue extension migration failed. Check SQLite schema, PostgreSQL access, and user anchors.");
  }
  process.exitCode = 1;
}
