// 移行済みのタスク経路。土台の動作確認を兼ねる。
const at = "2026-12-01T00:00:00Z";
export default {
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at)
      VALUES ('team', 'team', 'Team', '{}', '{}', '${at}');
    INSERT INTO project_refs(code, name, team_ids, synced_at) VALUES ('At', 'Actio', '["team"]', '${at}');`,
  steps: [
    { path: "/api/auth/me" },
    { path: "/api/teams" },
    { path: "/api/projects/cc" },
    { path: "/api/timetable" },
    { name: "作成", method: "POST", path: "/api/tasks", body: { title: "first", priority: "high" }, save: { task: "task.id" } },
    { path: "/api/tasks" },
    { path: "/api/tasks/{{task}}" },
    { name: "更新", method: "PATCH", path: "/api/tasks/{{task}}", body: { status: "in_progress" } },
    { name: "無いタスク", path: "/api/tasks/missing" },
    { name: "壊れた JSON", method: "POST", path: "/api/tasks", body: "{" },
    { path: "/api/teams/team/planning" },
    { path: "/api/teams/missing/planning" },
    { name: "削除", method: "DELETE", path: "/api/tasks/{{task}}" },
  ],
  tables: ["tasks"],
};
