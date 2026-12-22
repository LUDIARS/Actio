// 量。C++ 版の 1 回の問い合わせは 1,024 行までなので、使い続けると増える表を 1,100 行以上にして、一覧・計画・書き込み・
// WebSocket が Node と同じ全件を返すかを見る。
import { createRequire } from "node:module";
import { homedir } from "node:os";
import { join } from "node:path";

const bcrypt = createRequire(join(process.env.ACTIO_CPP_WORK ?? join(homedir(), ".cache/actio-cpp"), "node-ref/package.json"))("bcryptjs");
const secret = "fixture-only-secret";
const key = { "X-API-Client-ID": "scl_all", "X-API-Client-Secret": secret };
const rows = 1100;
const at = "2026-12-01T00:00:00Z";
// 作成時刻を 1 秒ずつずらす。同じ時刻の行は、Node では並びが決まらない。
const since = `timestamp '2026-01-01' + n * interval '1 second'`;
// ID の順と入れた順をそろえる。並びを決めない Node の一覧は、入れた順に返る。
const id = prefix => `'${prefix}' || to_char(n, 'FM0000')`;
const nth = (prefix, n) => prefix + String(n).padStart(4, "0");
const me = "actio-local";
const fill = (table, columns, values, count = rows) =>
  `INSERT INTO ${table}(${columns}) SELECT ${values} FROM generate_series(1, ${count}) AS n;`;
const big = "/api/teams/big";
const pm = "/api/pm/projects";
const patch = (name, sprint, revision, body) => ({ name, method: "PATCH", path: `${big}/planning/sprints/${sprint}`, body: { revision, reason: "r", ...body } });
// 途中で入れ替わる指紋は、有無だけを比べる。
const planning = { path: `${big}/planning`, volatile: ["tasks.*.fingerprint", "suggestions.*.tasks.*.fingerprint"] };
const order = Array.from({ length: 2400 }, (_, i) => nth("t", 2400 - i));

export default {
  settleMs: 500,
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('${me}', '2025-12-01', '2025-12-01')
      ON CONFLICT (id) DO UPDATE SET created_at = excluded.created_at;
    ${fill("users", "id, created_at, updated_at", `${id("u")}, ${since}, ${since}`)}
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at) VALUES ('big', 'big', 'Big', '{}', '{}', '${at}');
    ${fill("team_refs", "id, slug, name, cc_settings, settings, synced_at", `${id("team")}, ${id("team")}, 'Team ' || n, '{}', '{}', '${at}'`)}
    ${fill("team_members", "team_id, user_id, role", `'big', ${id("u")}, 'member'`)}
    ${fill("team_members", "team_id, user_id, role", `${id("team")}, 'u0001', 'leader'`)}
    ${fill("project_refs", "code, name, team_ids, synced_at", `${id("P")}, 'Project ' || n, '["big"]', '${at}'`)}
    ${fill("sprints", "id, team_id, name, goal, starts_on, ends_on, status, capacity_minutes, created_by, created_at, updated_at, cadence_days, original_ends_on, buffer_ends_on, revision",
      `${id("s")}, 'big', 'S' || n, 'goal', to_char(date '2020-01-01' + n, 'YYYY-MM-DD'), to_char(date '2020-01-01' + n, 'YYYY-MM-DD'), 'closed', 600, '${me}', ${since}, ${since}, 7, to_char(date '2020-01-01' + n, 'YYYY-MM-DD'), to_char(date '2020-01-01' + n, 'YYYY-MM-DD'), 0`)}
    INSERT INTO sprints(id, team_id, name, goal, starts_on, ends_on, status, capacity_minutes, created_by, created_at, updated_at, cadence_days, original_ends_on, buffer_ends_on, revision)
      VALUES ('now', 'big', 'Now', 'goal', '2026-12-01', '2027-12-01', 'active', 600, '${me}', '${at}', '${at}', 7, '2027-12-01', '2027-12-01', 0);
    ${fill("sprint_changes", "id, sprint_id, kind, actor_id, reason, before_json, after_json, created_at", `${id("c")}, 'now', 'goal', '${me}', ${id("r")}, '{}', '{}', '2026-12-01T00:00:00.000Z'`)}
    ${fill("tasks", "id, owner_id, assignee_id, title, team_id, lane, sprint_id, status, project_id, estimated_minutes, blocked_by, created_at, updated_at",
      // 1 本の長い依存の列と、終わったタスクと、スプリントのタスク。
      `${id("t")}, '${me}', 'u0001', 'Task ' || n, 'big', 'backlog', CASE WHEN n % 2 = 0 THEN 'now' END, CASE WHEN n > 1500 THEN 'done' ELSE 'open' END, 'P0001', 30,
       CASE WHEN n BETWEEN 2 AND 1500 THEN jsonb_build_array('t' || to_char(n - 1, 'FM0000')) ELSE '[]' END, ${since}, ${since}`, 2400)}
    ${fill("backlog_groups", "id, team_id, name, reason, created_by, created_at", `${id("g")}, 'big', 'G' || n, 'r', '${me}', ${since}`)}
    INSERT INTO groups(id, name, created_by, created_at) VALUES ('club', 'Club', '${me}', '2025-12-01');
    ${fill("groups", "id, name, created_by, created_at", `${id("club")}, 'Club ' || n, '${me}', ${since}`)}
    INSERT INTO group_members(id, group_id, user_id, role, joined_at) VALUES ('m', 'club', '${me}', 'owner', '2025-12-01');
    ${fill("group_members", "id, group_id, user_id, role, joined_at", `${id("m")}, 'club', ${id("u")}, 'member', ${since}`)}
    ${fill("group_members", "id, group_id, user_id, role, joined_at", `${id("o")}, ${id("club")}, '${me}', 'owner', ${since}`)}
    ${fill("group_events", "id, group_id, title, date, created_by, created_at", `${id("e")}, 'club', 'E' || n, to_char(date '2027-01-01' + n, 'YYYY-MM-DD'), '${me}', ${since}`)}
    ${fill("group_schedules", "id, group_id, title, day, period, created_by, created_at", `${id("gs")}, 'club', 'S' || n, 1, n, '${me}', ${since}`)}
    ${fill("user_project_roles", "id, user_id, group_id, role_name, created_at, updated_at", `${id("r")}, '${me}', ${id("club")}, 'role', ${since}, ${since}`)}
    ${fill("personal_events", "id, user_id, title, day, period, created_at, updated_at", `${id("pe")}, '${me}', ${id("P")}, 1, n, ${since}, ${since}`)}
    ${fill("plans", "id, user_id, name, start_period, created_at, updated_at", `${id("pl")}, '${me}', ${id("P")}, 1, ${since}, ${since}`)}
    ${fill("my_plans", "id, user_id, name, created_at, updated_at", `${id("mp")}, '${me}', ${id("P")}, ${since}, ${since}`)}
    ${fill("reminders", "id, user_id, title, remind_at, created_at, updated_at", `${id("re")}, '${me}', 'R' || n, to_char(date '2027-01-01' + n, 'YYYY-MM-DD') || 'T00:00:00.000Z', ${since}, ${since}`)}
    ${fill("user_preferences", "user_id, key, value, updated_at", `'${me}', ${id("key")}, 'v' || n, ${since}`)}
    ${fill("api_clients", "id, user_id, client_id, client_secret_hash, name, created_at, updated_at", `${id("ac")}, '${me}', ${id("scl")}, 'x', 'C' || n, ${since}, ${since}`)}
    INSERT INTO api_clients(id, user_id, client_id, client_secret_hash, name, scopes, created_at, updated_at) VALUES
      ('all', '${me}', 'scl_all', '${(bcrypt.default ?? bcrypt).hashSync(secret, 10)}', 'All', '["calendar", "reminders", "schedules", "tasks"]', '${at}', '${at}');
    ${fill("notifications", "id, user_id, event, channel, title, body, created_at", `${id("no")}, '${me}', 'e', 'in_app', 'N' || n, 'b', ${since}`)}
    ${fill("webhook_endpoints", "id, url, secret, created_by, created_at", `${id("w")}, 'https://example.invalid/' || n, 'never-shown', '${me}', ${since}`)}
    ${fill("notification_templates", "id, event, title, body, created_by, created_at, updated_at", `${id("nt")}, ${id("e")}, 'T', 'B', '${me}', ${since}, ${since}`)}
    ${fill("pm_projects", "id, name, source, source_config, sync_interval_minutes, owner_id, created_at, updated_at", `${id("pm")}, 'PM ' || n, 'github', '{"owner":"o","repo":"r"}', 0, '${me}', ${since}, ${since}`)}
    ${fill("pm_tasks", "id, project_id, external_id, title, status, due_date, estimated_hours, blocked_by, created_at, updated_at",
      `${id("pt")}, 'pm0001', n::text, 'PT ' || n, CASE WHEN n % 3 = 0 THEN 'closed' ELSE 'open' END, '2027-01-05', 2, CASE WHEN n > 1 THEN jsonb_build_array('pt' || to_char(n - 1, 'FM0000')) ELSE '[]' END, ${since}, ${since}`)}
    ANALYZE;`,
  steps: [
    { path: "/api/teams" }, { path: "/api/projects/cc" }, { path: "/api/teams/memberships/u0001" }, { path: "/api/projects/cc/P0001/sprints" },
    { path: `${big}/members` }, { path: `${big}/projects` }, { path: `${big}/critical-path` },
    planning,
    { path: `${big}/planning/sprints/now/history` },
    { name: "いまのスプリント", path: "/api/tasks?team_id=big&view=current_sprint" }, { name: "一覧", path: "/api/tasks?team_id=big&limit=500", volatile: ["nextCursor"] },
    { path: "/api/groups/my" }, { path: "/api/groups/club" }, { path: "/api/groups/club/events" }, { path: "/api/groups/users/search" }, { path: "/api/groups/club/modules" }, { path: "/api/profile/me/roles" },
    { path: "/api/user-prefs" }, { path: "/api/external/clients" },
    ...["calendar/events", "schedules/plans", "schedules/myplans", "reminders/reminders", "reminders/notifications", "reminders/webhooks",
      "tasks?project=P0001"].map(list => ({ path: `/api/external/${list}`, headers: key })),
    { path: pm }, { path: `${pm}/pm0001/tasks` }, { path: `${pm}/pm0001/analytics/critical-path` }, { path: `${pm}/pm0001/analytics/decomposition` }, { path: `${pm}/pm0001/analytics/report` },

    { name: "全件の並び替え", method: "PUT", path: `${big}/planning/order`, body: { taskIds: order } },
    { name: "作成", method: "POST", path: "/api/tasks", body: { title: "new", teamId: "big", assigneeId: "u0002", lane: "backlog", blockedBy: ["t0001"] }, save: { task: "task.id" } },
    { name: "依存の列の先頭を終える", method: "PATCH", path: "/api/tasks/t0001", body: { status: "done" } },
    { name: "見積もりの変更", method: "PATCH", path: "/api/tasks/t0700", body: { estimatedMinutes: 600 } },
    patch("割り当て", "now", 0, { action: "assign", taskId: "t0005" }),
    { name: "グループを解く", method: "DELETE", path: `${big}/planning/groups/g0001` },
    { name: "削除", method: "DELETE", path: "/api/tasks/t0003" },
    planning, { path: `${big}/critical-path` }, { path: `${big}/planning/sprints/now/history` },

    { ws: "group.join", payload: { groupId: "club0001" } },
    { ws: "group.create_event", payload: { groupId: "club", title: "全員に届く", date: "2027-01-06" } },
    { ws: "group.create_schedule", payload: { groupId: "club", title: "S", day: 1, period: 3 } },
    { ws: "pm.update_project", payload: { id: "pm0002", name: "改名" } },
  ],
  tables: [
    { query: "tasks", volatile: ["critical_path_computed_at"] }, "backlog_placements", "group_events",
    "SELECT kind, reason, before_json, after_json FROM sprint_changes ORDER BY created_at, event_order",
  ],
};
