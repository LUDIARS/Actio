// 担当 05: Cc からのチーム・プロジェクト同期。範囲ごとに独立して取り、失敗した範囲は前の行を残す。
const at = "2026-12-01T00:00:00Z";
const settings = '{"input_mode": "full"}';
const teams = {
  "": { json: { teams: [
    { id: "kept", slug: "kept-2", name: "新しい名前", repo_ids: ["actio", "a/b", "", 3, "x".repeat(129), "長".repeat(128)],
      settings: { lane: "local", repos: ["https://example.test/x"], repo_ids: ["ignored"], subsidiary_id: "偽", nested: { b: 1, a: [1.5, null] } } },
    { id: "fresh", slug: "fresh", name: "新規", settings: { repo_ids: ["from-settings"] }, repo_ids: null },
    { id: "bare", slug: "bare", name: "設定なし" } ] } },
  "sub one": { json: { teams: [{ id: "sub-team", slug: "s", name: "子会社", settings: { subsidiary_id: "偽" } }] } },
  "壊れた (b)~*'!": { json: { teams: [{ id: "partial", slug: "p", name: "入らない" }, { id: "bad", slug: "", name: "x" }] } },
  down: { status: 503, json: {} },
  text: { text: "not json" },
  after: { json: { teams: [{ id: "after-team", slug: "a", name: "最後の範囲" }] } },
};
const projects = { entries: [
  { code: "LP", project: "改名後", repo_origin: "https://example.test/lp", teams: [{ id: "kept" }], renamed_from: ["LwP", "LP", "bad code", "At", 3] },
  { code: "At", project: "Actio", teams: [{ id: "kept" }, { id: "kept" }], renamed_from: "Old" },
  { code: "Two", project: "2 チーム", teams: [{ id: "kept" }, { id: "fresh" }] },
  { code: "Same", project: "変わらない", teams: [{ id: "kept" }], renamed_from: { x: 1 } },
  { code: "Back", project: "戻った" } ] };
export default {
  env: { ACTIO_BACKGROUND_JOBS: "1", ACTIO_CC_SUBSIDIARY_IDS: " sub one ,壊れた (b)~*'!,down,,text, sub one,after" },
  mocks: { CONCORDIA_URL: call => {
    const url = new URL(call.path, "http://cc");
    if (url.pathname === "/v1/teams") return teams[url.searchParams.get("subsidiary_id") ?? ""];
    if (url.pathname === "/v1/project-codes/admin") return { json: projects };
    return { status: 404, json: {} };
  } },
  calls: call => /^\/v1\/(teams(\?|$)|project-codes\/)/.test(call.path) ? call : null,
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at) VALUES
      ('kept', 'kept', '前の名前', '{"old": true}', '${settings}', '${at}'), ('gone', 'gone', 'Cc から消えた', '{}', '{}', '${at}');
    INSERT INTO project_refs(code, name, team_ids, synced_at, removed_at) VALUES
      ('LwP', '改名前', '[]', '${at}', NULL), ('Same', '変わらない', '["kept"]', '${at}', NULL), ('Two', '2 チーム', '[]', '${at}', NULL),
      ('Gone', '消えた', '["kept"]', '${at}', NULL), ('Back', '戻った', '["kept"]', '${at}', '${at}'), ('local:x', '手元', '[]', '${at}', NULL);
    INSERT INTO tasks(id, owner_id, title, status, project_id, team_id, sprint_id, created_at, updated_at) VALUES
      ('renamed', 'actio-local', '改名に追従', 'open', 'LwP', NULL, NULL, '${at}', '${at}'),
      ('renamed-team', 'actio-local', '改名、チームあり', 'open', 'LwP', 'other', NULL, '${at}', '${at}'),
      ('old', 'actio-local', '文字列の改名元', 'done', 'Old', NULL, NULL, '${at}', '${at}'),
      ('bound', 'actio-local', 'チームが付く', 'open', 'At', NULL, NULL, '${at}', '${at}'),
      ('in-sprint', 'actio-local', 'スプリント中', 'open', 'At', NULL, 'sprint', '${at}', '${at}'),
      ('two', 'actio-local', '2 チーム', 'open', 'Two', NULL, NULL, '${at}', '${at}'),
      ('same', 'actio-local', '変わらない', 'open', 'Same', NULL, NULL, '${at}', '${at}'),
      ('gone', 'actio-local', '消えたプロジェクト', 'open', 'Gone', NULL, NULL, '${at}', '${at}');`,
  steps: [{ path: "/api/health/live", ignoreBody: true }],
  tables: ["team_refs", "project_refs", "SELECT id, title, project_id, team_id, sprint_id, updated_at FROM tasks ORDER BY id"],
  settleMs: 1500,
};
