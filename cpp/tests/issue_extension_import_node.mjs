import assert from "node:assert/strict";
import { mkdtemp, rm, rmdir } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { DatabaseSync } from "node:sqlite";
import { test } from "node:test";
import { importIssueExtensions } from "../migration/issue_extension_import.mjs";
import { openIssueExtensionRows } from "../migration/issue_extension_rows.mjs";

test("moves SQLite IDs, nullable replies, timestamps and JSON in an idempotent transaction", async () => {
  const directory = await mkdtemp(join(tmpdir(), "actio-issue-import-"));
  const path = join(directory, "extensions.sqlite");
  let source;
  try {
    const seed = new DatabaseSync(path);
    try {
      seed.exec([
        "CREATE TABLE comments(id, target_type, target_id, author_id, body, reply_to, created_at, updated_at);",
        "CREATE TABLE custom_field_values(id, module_id, field_id, target_type, target_id, value, updated_at);",
        "INSERT INTO comments VALUES ('c1', 'task', 't1', 'u1', 'original', NULL, 1700000000, 1700000020);",
        "INSERT INTO comments VALUES ('c2', 'task', 't1', 'u1', 'reply', 'c1', 1700000001, 1700000001);",
        "INSERT INTO custom_field_values VALUES ('f1', 'mod', 'state', 'task', 't1', '{\"nested\":[null,false]}', 1700000000);",
      ].join("\n"));
    } finally {
      seed.close();
    }
    source = openIssueExtensionRows(path);
    const dry = await importIssueExtensions(source);
    assert.deepEqual(dry.issue_links, { present: false, read: 0, inserted: 0, existing: 0 });
    assert.equal(dry.comments.read, 2);
    const stored = new Map();
    const statements = [];
    const target = { async query(sql, params) {
      statements.push(sql);
      if (!params) return;
      assert.match(sql, /ON CONFLICT DO NOTHING/);
      if (stored.has(params[0])) return { rowCount: 0 };
      stored.set(params[0], params);
      return { rowCount: 1 };
    } };
    assert.equal((await importIssueExtensions(source, target)).comments.inserted, 2);
    assert.equal((await importIssueExtensions(source, target)).custom_field_values.existing, 1);
    assert.deepEqual(stored.get("c1"), [
      "c1", "task", "t1", "u1", "original", null, "2023-11-14T22:13:20.000", "2023-11-14T22:13:40.000",
    ]);
    assert.equal(stored.get("c2")[5], "c1");
    assert.equal(stored.get("f1")[5], '{"nested":[null,false]}');
    assert.equal(statements.at(-1), "COMMIT");

    const failing = { async query(sql, params) {
      statements.push(sql);
      if (params) throw new Error("foreign key");
    } };
    await assert.rejects(importIssueExtensions(source, failing), /foreign key/);
    assert.equal(statements.at(-1), "ROLLBACK");
  } finally {
    source?.close();
    await rm(path, { force: true });
    await rmdir(directory);
  }
});
