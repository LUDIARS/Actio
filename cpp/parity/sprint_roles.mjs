// スクラムマスター役の付け外しと、名乗った要求の書き込み制限。要求はすべてローカルモードの持ち主として届く。
const at = "2026-12-01T00:00:00Z";
const base = "/api/teams/team/planning/scrum-master";
const master = { "X-Actio-Scrum-Master": "terpsichore", "X-Actio-AI-Session": "cc-1" };
const compareHeaders = ["content-type", "cache-control"];
export default {
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}'), ('other', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at)
      VALUES ('team', 'team', 'Team', '{}', '{}', '${at}'), ('auto', 'auto', 'Auto', '{}', '{}', '${at}');
    INSERT INTO api_clients(id, user_id, client_id, client_secret_hash, name, scopes, is_active) VALUES
      ('row-own', 'actio-local', 'own', 'x', 'own', '["scrum-master"]', true),
      ('row-off', 'actio-local', 'off', 'x', 'off', '["scrum-master"]', false),
      ('row-scope', 'actio-local', 'scope', 'x', 'scope', '["tasks"]', true),
      ('row-other', 'other', 'other', 'x', 'other', '["scrum-master"]', true);
    INSERT INTO autonomous_sprint_runs(id, team_id, sprint_id, client_id, status, revision, cycle, stalled_after_minutes)
      VALUES ('run', 'auto', 'sprint', 'row-own', 'running', 0, 1, 60);`,
  steps: [
    { name: "割当なし", path: base, compareHeaders },
    { name: "無いチーム", path: "/api/teams/missing/planning/scrum-master" },
    { name: "割当なしで外す", method: "DELETE", path: base, compareHeaders },
    { name: "この PC のセッションへ割当", method: "PUT", path: base, body: {}, headers: { "X-Actio-AI-Session": "cc-1" }, compareHeaders },
    { name: "割当の表示", path: base },
    { name: "API クライアントへ割当", method: "PUT", path: base, body: { clientId: " own " } },
    { name: "割当の表示 (API クライアント)", path: base },
    { name: "無効なクライアント", method: "PUT", path: base, body: { clientId: "off" } },
    { name: "scope の無いクライアント", method: "PUT", path: base, body: { clientId: "scope" } },
    { name: "他人のクライアント", method: "PUT", path: base, body: { clientId: "other" } },
    { name: "無いクライアント", method: "PUT", path: base, body: { clientId: "missing" } },
    { name: "明示の null", method: "PUT", path: base, body: { clientId: null }, headers: { "X-Actio-AI-Session": "a.b" } },
    { name: "壊れた JSON", method: "PUT", path: base, body: "{", differs: "Z1: zod の文言" },
    { name: "知らない項目", method: "PUT", path: base, body: { other: 1 }, differs: "Z1: zod の文言" },
    { name: "空のクライアント", method: "PUT", path: base, body: { clientId: " " }, differs: "Z1: zod の文言" },
    { name: "自律モードのチーム", method: "PUT", path: "/api/teams/auto/planning/scrum-master", body: {} },
    { name: "名乗ったまま外す", method: "DELETE", path: base, headers: master },
    { name: "名乗ったままタスクを作る", method: "POST", path: "/api/tasks", body: { title: "no" }, headers: master },
    { name: "名乗ったまま移行済み経路を変える", method: "PATCH", path: "/api/tasks/missing", body: { status: "done" }, headers: { "X-Actio-Scrum-Master": "" } },
    { name: "名乗ったまま読む", path: "/api/tasks", headers: master },
    ...["POST", "PUT", "PATCH", "DELETE"].flatMap(method => ["/api/nothing", "/api/tasks/a/nothing", "/api/teams/team/planning/sprints/s/phase/nothing"]
      .map(path => ({ name: `名乗ったまま無い経路 ${method} ${path}`, method, path, headers: master }))),
    { name: "名乗ったまま無い経路を読む", path: "/api/nothing", headers: master },
    { name: "名乗らずに無い経路へ書く", method: "POST", path: "/api/nothing" },
    { name: "名乗ったまま /api の外へ書く", method: "POST", path: "/nothing", headers: master },
    { name: "外す", method: "DELETE", path: base },
    { name: "外した後", path: base },
  ],
  tables: ["sprint_scrum_masters", "sprint_scrum_master_events", "tasks"],
};
