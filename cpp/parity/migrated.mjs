// 段階 2〜5 で移行済みの経路を、いまの Node 版と突き合わせる (チーム・計画・グループ・拡張・PM)。
const at = "2026-12-01T00:00:00Z";
const team = "/api/teams/team";
export default {
  env: { ACTIO_CONFIG_KEY: "parity-fixture-key-32-characters!!" },
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}'), ('other', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at)
      VALUES ('team', 'team', 'Team', '{}', '{}', '${at}');
    INSERT INTO project_refs(code, name, team_ids, synced_at) VALUES ('At', 'Actio', '["team"]', '${at}');
    INSERT INTO groups(id, name, created_by, created_at) VALUES ('group', 'Group', 'actio-local', '${at}');
    INSERT INTO group_members(id, group_id, user_id, role, joined_at)
      VALUES ('m1', 'group', 'actio-local', 'leader', '${at}'), ('m2', 'group', 'other', 'member', '${at}');`,
  steps: [
    { path: `${team}/members` },
    { name: "メンバー登録", method: "PUT", path: `${team}/members/other`, body: { role: "member" } },
    { name: "役割の誤り", method: "PUT", path: `${team}/members/other`, body: { role: "owner" } },
    { path: `${team}/members` },
    { path: "/api/teams/memberships/other" },
    { path: `${team}/settings` },
    { name: "設定変更", method: "PATCH", path: `${team}/settings`, body: { sprint_length_days: 14, notify_before_minutes: 30 } },
    { path: `${team}/projects` },
    { path: `${team}/critical-path` },
    { name: "タスク A", method: "POST", path: "/api/tasks", body: { title: "A", teamId: "team", assigneeId: "actio-local", lane: "backlog", projectId: "At" }, save: { a: "task.id" } },
    { name: "タスク B", method: "POST", path: "/api/tasks", body: { title: "B", teamId: "team", assigneeId: "actio-local", lane: "backlog", projectId: "At", deadline: "2027-01-08", blockedBy: ["{{a}}"] }, save: { b: "task.id" } },
    { path: `${team}/planning`, volatile: ["tasks.*.fingerprint"], save: { fa: "backlog.0.fingerprint", fb: "backlog.1.fingerprint" } },
    { name: "並び替え", method: "PUT", path: `${team}/planning/order`, body: { taskIds: ["{{b}}", "{{a}}"] } },
    { name: "スプリント作成", method: "POST", path: `${team}/planning/sprints`,
      body: { name: "S1", goal: "g", startsOn: "2027-01-04", endsOn: "2027-01-10", bufferEndsOn: "2027-01-12", cadenceDays: 7 }, save: { sprint: "sprint.id" } },
    { name: "割り当て", method: "PATCH", path: `${team}/planning/sprints/{{sprint}}`, body: { action: "assign", revision: 0, taskId: "{{a}}", reason: "r" } },
    { path: `${team}/planning/sprints/{{sprint}}/history` },
    { path: `${team}/planning`, volatile: ["tasks.*.fingerprint"] },
    { name: "完了", method: "PATCH", path: "/api/tasks/{{b}}", body: { status: "done" } },
    { path: "/api/tasks?view=current_sprint&team_id=team" },
    { path: "/api/tasks?team_id=team&limit=1", volatile: ["nextCursor"] },
    { name: "PUT での更新", method: "PUT", path: "/api/tasks/{{a}}", body: { title: "A2" } },
    { name: "カテゴリ登録", method: "POST", path: "/api/tasks/categories", body: { name: "家事" } },
    { path: "/api/tasks/categories" },
    { path: "/api/groups/group/events" },
    { name: "予定作成", method: "POST", path: "/api/groups/group/events", body: { title: "E", date: "2027-01-05" }, save: { event: "event.id" } },
    { name: "予定更新", method: "PUT", path: "/api/groups/group/events/{{event}}", body: { title: "E2" } },
    { name: "予定削除", method: "DELETE", path: "/api/groups/group/events/{{event}}" },
    { ws: "connect", volatile: ["session_id"] },
    { ws: "group.create_event", payload: { groupId: "group", title: "W", date: "2027-01-06" }, save: { wsEvent: "payload.event.id" } },
    { ws: "group.delete_event", payload: { groupId: "group", eventId: "{{wsEvent}}" } },
    { ws: "group.create_event", payload: { groupId: "missing", title: "W", date: "2027-01-06" } },
    // Node 版は PostgreSQL で issue_links・comments の表を宣言しておらず 500 になる。C++ 候補は cpp/sql の表を使う。
    { name: "リンク", method: "POST", path: "/api/links", body: { fromType: "task", fromId: "{{a}}", toType: "task", toId: "{{b}}", linkType: "blocks" }, differs: "Node は PostgreSQL で 500" },
    { path: "/api/links/task/{{a}}", differs: "Node は PostgreSQL で 500" },
    { name: "コメント", method: "POST", path: "/api/comments", body: { targetType: "task", targetId: "{{a}}", body: "hi" }, differs: "Node は PostgreSQL で 500" },
    { path: "/api/comments/task/{{a}}", differs: "Node は PostgreSQL で 500" },
    { path: "/api/custom-fields/definitions" },
    { name: "PM 作成", method: "POST", path: "/api/pm/projects", body: { name: "P", source: "github", sourceConfig: { owner: "o", repo: "r", token: "fixture-only" } }, save: { pm: "project.id" } },
    { path: "/api/pm/projects" },
    { path: "/api/pm/projects/{{pm}}/tasks" },
    { path: "/api/pm/projects/{{pm}}/reminders" },
    { path: "/api/pm/projects/{{pm}}/analytics/critical-path" },
    { path: "/api/public/issues?project=At" },
    { name: "外部 API 資格情報なし", path: "/api/external/calendar/events" },
  ],
  tables: ["team_members", "sprints", "sprint_changes", "backlog_placements", "group_events", { query: "pm_projects", volatile: ["source_config.token"] },
    "SELECT title, status, lane, team_id, project_id FROM tasks ORDER BY title"],
};
