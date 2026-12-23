// 移行済みの書き込みの経路に、JSON でない本文を送ったときの応答。
// Node は経路によって、共通の処理で invalid_json を返すか、本文を null と読んで自分の文を返す。
const at = "2026-12-01T00:00:00Z";
const same = [
  ["POST", "/api/tasks"], ["PATCH", "/api/tasks/task"], ["PATCH", "/api/tasks/task/lane"], ["PATCH", "/api/teams/team/settings"],
  ["PUT", "/api/teams/team/members/peer"], ["POST", "/api/groups/group/events"], ["PUT", "/api/groups/group/events/none"],
  ["POST", "/api/groups/group/schedules"], ["POST", "/api/groups/none/events"], ["POST", "/api/pm/tasks/none/validate"],
  ["PUT", "/api/custom-fields/module/field/task/task"],
];
// C++ は invalid_json のまま。Node は null を検査したときの文 (多くは zod) を返す。
const worded = [
  ["POST", "/api/tasks/categories"], ["POST", "/api/teams/team/planning/groups"], ["PUT", "/api/teams/team/planning/order"],
  ["POST", "/api/teams/team/planning/sprints"], ["PATCH", "/api/teams/team/planning/sprints/sprint"], ["POST", "/api/pm/projects"],
  ["POST", "/api/pm/conflicts/none/resolve"],
];
const send = more => ([method, path]) => ({ name: `${method} ${path}`, method, path, body: "{", ...more });
export default {
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}'), ('peer', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at) VALUES ('team', 'team', 'Team', '{}', '{}', '${at}');
    INSERT INTO team_members(team_id, user_id, role) VALUES ('team', 'actio-local', 'leader');
    INSERT INTO groups(id, name, created_by, created_at) VALUES ('group', 'Group', 'actio-local', '${at}');
    INSERT INTO group_members(id, group_id, user_id, role, joined_at) VALUES ('m', 'group', 'actio-local', 'leader', '${at}');
    INSERT INTO sprints(id, team_id, name, starts_on, ends_on, status, created_by, cadence_days, original_ends_on, buffer_ends_on)
      VALUES ('sprint', 'team', 'S', '2026-12-01', '2026-12-14', 'planning', 'actio-local', 14, '2026-12-14', '2026-12-14');
    INSERT INTO tasks(id, owner_id, assignee_id, team_id, lane, title, status, created_at, updated_at)
      VALUES ('task', 'actio-local', 'actio-local', 'team', 'daily', 'T', 'open', '${at}', '${at}');`,
  steps: [...same.map(send()), ...worded.map(send({ differs: "Z1: 検査の文言" }))],
  tables: ["tasks", "sprints"],
};
