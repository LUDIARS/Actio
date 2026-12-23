// C++ 版が使う表について、本番の DB を調べる SQL と、足りない表を作る SQL を作る。
//   cpp/sql/check_schema.sql    読むだけ。足りない表・列・一意の索引、型の違いを 1 行ずつ返す。0 行なら足りている
//   cpp/sql/node_undeclared.sql Node の起動時 migration が作らない表のうち、C++ 版が使うもの
// run.mjs が照合のたびに作り直して、置いてある内容と違えば止める。直すときは node scripts/cpp-parity/run.mjs --write-schema。
import { existsSync, readdirSync, readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";

const literal = value => `'${value.replaceAll("'", "''")}'`;
const target = text => /^(?:CREATE TABLE|ALTER TABLE|CREATE (?:UNIQUE )?INDEX .*? ON) "(\w+)"/.exec(text)?.[1];

/** C++ のソースに出てくる表。`known` に無い語 (列名や CTE) は落とす。 */
export function usedTables(root, known) {
  const found = new Set();
  const visit = dir => {
    for (const entry of readdirSync(dir, { withFileTypes: true })) {
      if (entry.name === "tests" || entry.name === "contracts") continue;
      if (entry.isDirectory()) visit(join(dir, entry.name));
      else if (/\.(cpp|hpp)$/.test(entry.name))
        // 1 語の名前は普通の語とも重なるので、SQL の語の後ろだけを数える。
        for (const [, keyword, name] of readFileSync(join(dir, entry.name), "utf8").matchAll(/\b((?:FROM|JOIN|INTO|UPDATE|TABLE)\s+)?(\w+)\b/g))
          if (known.has(name) && (keyword || name.includes("_"))) found.add(name);
    }
  };
  for (const dir of ["cpp/src", "cpp/areas", "cpp/include"]) visit(join(root, dir));
  return [...found].sort();
}

/** 宣言されたスキーマ (drizzle-kit export の文) のうち、`tables` を作る文。 */
export function undeclaredSql(statements, tables) {
  const wanted = statements.filter(text => tables.includes(target(text)));
  const guarded = text => {
    if (text.startsWith("CREATE TABLE")) return `${text.replace("CREATE TABLE", "CREATE TABLE IF NOT EXISTS")};`;
    if (/^CREATE (UNIQUE )?INDEX/.test(text)) return `${text.replace("INDEX", "INDEX IF NOT EXISTS")};`;
    const name = /ADD CONSTRAINT "(\w+)"/.exec(text)?.[1];
    if (!name) throw new Error(`2 回流せる形にできない文です: ${text}`);
    return `DO $$ BEGIN\n  IF NOT EXISTS (SELECT 1 FROM pg_constraint WHERE conname = ${literal(name)}) THEN\n    ${text};\n  END IF;\nEND $$;`;
  };
  return `-- Node の起動時 migration が作らない表のうち、C++ 版が使うもの。スキーマの宣言 (src/db) から作った。
-- 2 回流しても同じ結果になる。既にある表の列は変えない。先に check_schema.sql で足りない表を確かめる。
-- 作り直し: node scripts/cpp-parity/run.mjs --write-schema
BEGIN;
${wanted.map(guarded).join("\n")}
COMMIT;
`;
}

/** 本番の DB に流す検査。`query` は基準の DB の 1 列を行の配列で返す。 */
export function checkSql(query, tables) {
  const list = tables.map(literal).join(",");
  const columns = query(`SELECT table_name || '|' || column_name || '|' || udt_name FROM information_schema.columns
    WHERE table_schema = 'public' AND table_name IN (${list}) ORDER BY table_name, ordinal_position`);
  const uniques = query(uniqueKeys(`AND t.relname IN (${list})`));
  const values = rows => rows.map(row => `  (${row.split("|").map(literal).join(", ")})`).join(",\n");
  return `-- C++ 版が使う表が、つないだ DB にそろっているかを調べる。読むだけで、何も変えない。0 行なら足りている。
--   psql "$DATABASE_URL" -f cpp/sql/check_schema.sql
-- 作り直し: node scripts/cpp-parity/run.mjs --write-schema
WITH expected_column(table_name, column_name, type) AS (VALUES
${values(columns)}
), expected_unique(table_name, keys) AS (VALUES
${values(uniques)}
), actual AS (
  SELECT table_name, column_name, udt_name, is_nullable, column_default, is_identity, is_generated
  FROM information_schema.columns WHERE table_schema = 'public'
), actual_unique AS (
  SELECT split_part(key, '|', 1) AS table_name, split_part(key, '|', 2) AS keys FROM (${uniqueKeys("")}) q(key)
), missing_table AS (
  SELECT DISTINCT table_name FROM expected_column e WHERE NOT EXISTS (SELECT 1 FROM actual a WHERE a.table_name = e.table_name)
)
SELECT '表が無い' AS problem, table_name, '' AS detail FROM missing_table
UNION ALL
SELECT '列が無い', e.table_name, e.column_name || ' ' || e.type FROM expected_column e
  LEFT JOIN actual a USING (table_name, column_name)
  WHERE a.column_name IS NULL AND e.table_name NOT IN (SELECT table_name FROM missing_table)
UNION ALL
SELECT '型が違う', e.table_name, e.column_name || ': ' || a.udt_name || ' (期待 ' || e.type || ')' FROM expected_column e
  JOIN actual a USING (table_name, column_name) WHERE a.udt_name <> e.type
UNION ALL
SELECT 'C++ 版が知らない必須の列', a.table_name, a.column_name FROM actual a
  WHERE a.table_name IN (SELECT table_name FROM expected_column) AND a.is_nullable = 'NO' AND a.column_default IS NULL
    AND a.is_identity = 'NO' AND a.is_generated = 'NEVER'
    AND NOT EXISTS (SELECT 1 FROM expected_column e WHERE e.table_name = a.table_name AND e.column_name = a.column_name)
UNION ALL
SELECT '一意の索引が無い', e.table_name, e.keys FROM expected_unique e
  WHERE e.table_name NOT IN (SELECT table_name FROM missing_table)
    AND NOT EXISTS (SELECT 1 FROM actual_unique a WHERE a.table_name = e.table_name AND a.keys = e.keys)
ORDER BY 2, 1, 3;
`;
}

// ON CONFLICT と二重登録の防止が頼る、主キーと一意の索引。式と条件も含めて比べる。
function uniqueKeys(filter) {
  return `SELECT DISTINCT t.relname || '|' || (SELECT string_agg(pg_get_indexdef(i.indexrelid, n, true), ', ' ORDER BY n)
    FROM generate_series(1, i.indnkeyatts) n) || COALESCE(' WHERE ' || pg_get_expr(i.indpred, i.indrelid), '') AS key
    FROM pg_index i JOIN pg_class t ON t.oid = i.indrelid JOIN pg_namespace s ON s.oid = t.relnamespace
    WHERE s.nspname = 'public' AND i.indisunique ${filter} ORDER BY 1`;
}

/** 置いてある SQL を作り直した内容と比べる。`write` なら書く。 */
export function keepFile(path, text, write) {
  if (write) writeFileSync(path, text);
  else if (!existsSync(path) || readFileSync(path, "utf8").replaceAll("\r\n", "\n") !== text)
    throw new Error(`${path} がいまのスキーマと合いません。node scripts/cpp-parity/run.mjs --write-schema で作り直してください`);
}

/** 空の DB に流す、表の全体。`dump` は照合の基準にした DB の pg_dump --schema-only。 */
export function schemaSql(dump) {
  const kept = dump.split("\n").filter(line => !/^(--|SET |SELECT pg_catalog\.set_config|\\)/.test(line)).join("\n").replace(/\n{2,}/g, "\n\n").trim();
  return `-- Actio の表の全体。空の DB に actio_admin db-apply が流す。すでに表がある DB には流さない。
-- Node 版の起動時の変更と宣言から作った DB と同じになる。ここを直しても既存の DB は変わらないので、変更は migrations/ に足す。
-- 作り直し: node scripts/cpp-parity/run.mjs --write-schema
${kept}
`;
}
