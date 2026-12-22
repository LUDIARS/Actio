// 担当 05: タスクの状態変化を Cc の変更列へ送る。失敗しても応答は変わらない。
const at = "2026-12-01T00:00:00Z";
export default {
  mocks: { CONCORDIA_URL: call => ({ status: call.body.includes("task-status:t1:done") ? 409 : 201, json: {} }) },
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at) VALUES ('team', 'team', 'Team', '{}', '{}', '${at}');
    INSERT INTO project_refs(code, name, team_ids, synced_at) VALUES ('At', 'Actio', '["team"]', '${at}');
    INSERT INTO tasks(id, owner_id, title, status, project_id, source, source_ref, created_at, updated_at) VALUES
      ('t1', 'actio-local', '起点つき', 'open', 'At', 'manual', 'ref-1', '${at}', '${at}'),
      ('t2', 'actio-local', 'プロジェクトなし', 'open', NULL, NULL, NULL, '${at}', '${at}'),
      ('t3', 'actio-local', '${"a".repeat(199)}😀あふれる', 'open', 'At', NULL, NULL, '${at}', '${at}');`,
  steps: [
    { name: "着手", method: "PATCH", path: "/api/tasks/t1", body: { status: "in_progress" } },
    { name: "題だけ", method: "PATCH", path: "/api/tasks/t1", body: { title: "改名" } },
    { name: "同じ状態", method: "PATCH", path: "/api/tasks/t1", body: { status: "in_progress" } },
    { name: "完了", method: "PATCH", path: "/api/tasks/t1", body: { status: "done" } },
    { name: "プロジェクトなし", method: "PATCH", path: "/api/tasks/t2", body: { status: "done" } },
    { name: "長い題", method: "PATCH", path: "/api/tasks/t3", body: { status: "blocked" } },
    { name: "失敗", method: "PATCH", path: "/api/tasks/t1", body: { status: "nope" } },
  ],
  // Node 版は同期とほかの担当の定期処理も同じ宛先へ送る。ここでは変更列だけを比べ、記録の鍵にある時刻は伏せる。
  calls: call => call.path === "/v1/management/events"
    ? { ...call, body: { ...call.body, event_key: call.body.event_key.replace(/:\d{13}$/, ":<now>") } } : null,
  settleMs: 500,
};
