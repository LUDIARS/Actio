// PRAEFORMA_URL が無い、または使えない配備。接続先を作る位置が経路で違い、修正タスクの登録だけが 500 になる。
const at = "2026-12-01T00:00:00Z";
const root = "/api/teams/team/planning/praeforma/projects";
const deadline = "2026-12-24T10:00:00Z";
const fails = "接続先が使えない配備では 502 か 500 になる";
export default {
  env: { PRAEFORMA_URL: "http://user@127.0.0.1:9" },
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at) VALUES ('team', 'team', 'Team', '{}', '{}', '${at}');`,
  steps: [
    { fails, path: root },
    { fails, path: `${root}/P/specs/x` },
    { name: "入力の検査が先", method: "POST", path: `${root}/P/specs/x/backlog`, body: {} },
    { fails, method: "POST", path: `${root}/P/specs/x/backlog`, body: { fingerprint: "f", assigneeId: "a", deadline, estimatedMinutes: 1, reviewNote: "n" } },
    { fails, path: `${root}/P/revision-tasks` },
    { fails, path: `${root}/P/revision-tasks/x` },
    { fails, path: `${root}/P/revision-tasks/x/images/s` },
    { fails, path: `${root}/P/implementation` },
    // 500 の本文と種類は全体のエラー応答 (担当02) が決めるので、ここでは status だけを比べる。
    { name: "修正の登録は 500", fails, method: "POST", path: `${root}/P/revision-tasks/x/backlog`, body: { assigneeId: "a", deadline, estimatedMinutes: 1, note: "n" },
      ignoreBody: true, compareHeaders: [] },
  ],
  tables: ["tasks"],
};
