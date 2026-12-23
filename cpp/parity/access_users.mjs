// 認証: トークンの利用者として、段階 2〜5 の経路 (タスク・拡張データ・チーム・計画・グループ・PM) を通す。
// 立場ごとの答え (匿名・チームの一員・リーダー・部外者・管理者) を、読むだけの経路は全部の組み合わせで比べる。
import { createHmac } from "node:crypto";

const secret = "parity-fixture-only";
const part = value => Buffer.from(JSON.stringify(value)).toString("base64url");
const bearer = (sub, role = "general") => {
  const data = `${part({ alg: "HS256", typ: "JWT" })}.${part({ iat: 1_798_000_000, exp: 4_000_000_000, sub, role })}`;
  return { authorization: `Bearer ${data}.${createHmac("sha256", secret).update(data).digest("base64url")}` };
};
const people = { 匿名: undefined, 一員: bearer("member"), リーダー: bearer("leader"), 部外者: bearer("outsider"), 管理者: bearer("root", "admin") };
const all = Object.keys(people);
const at = "2026-12-01T00:00:00Z";
const noTable = "Node は PostgreSQL で 500";

/** 同じ要求を、立場を変えて送る。only を付けなければ全員。 */
const each = (method, path, body, { only = all, ...rest } = {}) =>
  only.map(who => ({ name: `${who}: ${method} ${path}${rest.about ? ` (${rest.about})` : ""}`, method, path, headers: people[who],
    ...(body !== undefined && { body: typeof body === "function" ? body(who) : body }), ...rest, about: undefined }));
const as = (who, name, method, path, body, rest) => ({ name: `${who}: ${name}`, method, path, headers: people[who], ...(body !== undefined && { body }), ...rest });
const task = (id, owner, assignee, team, extra = "'open', 'daily'") =>
  `('${id}', '${owner}', ${assignee ? `'${assignee}'` : "NULL"}, '題 ${id}', ${team ? `'${team}'` : "NULL"}, ${extra}, '${at}', '${at}')`;
// Node は並び順を決めずに読むので、行は C++ 版が返す順 (ID 順) に入れておく。
const team = "/api/teams/team", tasks = ["mine", "given", "shared", "hidden", "foreign", "missing"];

export default {
  env: { ACTIO_LOCAL_MODE: "0", JWT_SECRET: secret, ACTIO_PUBLIC_URL: "https://actio.example.test/", CERNERE_FRONTEND_URL: "https://login.example.test/",
    ACTIO_CONFIG_KEY: "parity-fixture-key-32-characters!!" },
  seed: `
    INSERT INTO users(id, major, created_at, updated_at) SELECT id, NULL, '${at}', '${at}' FROM unnest(ARRAY['leader','member','outsider','root']) AS id;
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at) VALUES
      ('other', 'other', 'Other', '{}', '{}', '${at}'), ('team', 'team', 'Team', '{}', '{}', '${at}');
    INSERT INTO team_members(team_id, user_id, role) VALUES ('gone', 'member', 'leader'), ('team', 'leader', 'leader'), ('team', 'member', 'member');
    INSERT INTO project_refs(code, name, team_ids, synced_at) VALUES ('At', 'Actio', '["team"]', '${at}');
    INSERT INTO groups(id, name, created_by, created_at) VALUES ('group', 'Group', 'leader', '${at}');
    INSERT INTO group_members(id, group_id, user_id, role, joined_at) VALUES ('m1', 'group', 'leader', 'leader', '${at}'), ('m2', 'group', 'member', 'member', '${at}');
    INSERT INTO tasks(id, owner_id, assignee_id, title, team_id, status, lane, created_at, updated_at) VALUES
      ${[task("mine", "member"), task("given", "leader", "member"), task("shared", "leader", "leader", "team"), task("hidden", "outsider"),
         task("foreign", "outsider", "member", "other"), task("done", "member", "member", "team", "'done', 'daily'")].join(",\n      ")};
    INSERT INTO pm_projects(id, name, source, source_config, last_synced_at, owner_id, created_at, updated_at) VALUES ('pm', 'P', 'github', '{"owner":"o","repo":"r"}', '2999-01-01T00:00:00.000Z', 'leader', '${at}', '${at}');
    INSERT INTO pm_tasks(id, project_id, external_id, title, status, assignees, labels, blocked_by, created_at, updated_at)
      VALUES ('pt', 'pm', '1', 'PM の題', 'open', '[]', '[]', '[]', '${at}', '${at}');`,
  steps: [
    // ─── 読むだけ ───
    ...["/api/auth/me", "/api/teams", "/api/projects/cc", "/api/tasks", "/api/tasks?scope=assigned", "/api/tasks?scope=all", "/api/tasks?scope=group",
      "/api/tasks?groupId=group", "/api/tasks?team_id=team", "/api/tasks?team_id=other", "/api/tasks?team_id=missing", "/api/tasks?view=current_sprint&team_id=team",
      "/api/tasks?scope=all&status=done", "/api/tasks?scope=all&assignee=member", "/api/tasks?scope=all&format=memoria", "/api/tasks?limit=x", "/api/tasks/categories",
      ...tasks.map(id => `/api/tasks/${id}`), "/api/custom-fields/definitions"].flatMap(path => each("GET", path)),
    ...["members", "settings", "projects", "critical-path", "planning", "planning/sprints/missing/history"].flatMap(view =>
      ["team", "other", "gone", "missing"].flatMap(id => each("GET", `/api/teams/${id}/${view}`))),
    ...["/api/teams/memberships/member", "/api/groups/group/events", "/api/groups/missing/events", "/api/pm/projects", "/api/pm/projects/pm", "/api/pm/projects/pm/tasks",
      "/api/pm/projects/pm/conflicts", "/api/pm/projects/pm/reminders", "/api/pm/projects/pm/analytics/critical-path", "/api/pm/projects/pm/analytics/decomposition",
      "/api/pm/tasks/pt", "/api/pm/tasks/pt/history", "/api/pm/tasks/pt/validation"].flatMap(path => each("GET", path)),
    // コメントとつながりは Node が PostgreSQL で動かないので、C++ 版の答えを記録する。決まりは spec/feature/task-visibility.md §4。
    ...["comments", "links"].flatMap(kind => tasks.flatMap(id => each("GET", `/api/${kind}/task/${id}`, undefined, { differs: noTable }))),
    ...tasks.flatMap(id => each("GET", `/api/custom-fields/task/${id}`, undefined, { differs: noTable })),

    // ─── タスクを書く ───
    ...each("POST", "/api/tasks", who => ({ title: `${who} の用事`, details: "本文" })),
    ...each("POST", "/api/tasks", who => ({ title: `${who} のチームの用事`, teamId: "team", lane: "backlog", projectId: "At", assigneeId: "member" })),
    ...each("POST", "/api/tasks", { title: "部外者に渡す", teamId: "team", assigneeId: "outsider", lane: "backlog" }),
    as("一員", "リーダーのいるだけのチーム", "POST", "/api/tasks", { title: "x", teamId: "gone", lane: "backlog", assigneeId: "member" }),
    ...each("POST", "/api/tasks", who => ({ title: `${who} の取り込み`, source: "cc-command", source_ref: "same", teamId: "team", assigneeId: "member" })),
    ...each("POST", "/api/tasks", "{", { only: ["匿名", "一員"], about: "壊れた JSON" }),
    ...["mine", "shared", "hidden", "foreign", "missing"].flatMap(id => each("PATCH", `/api/tasks/${id}`, who => ({ requirements: `${who} が書いた` }))),
    ...each("PATCH", "/api/tasks/hidden", "{", { about: "本文より先に 403" }),
    ...each("PATCH", "/api/tasks/missing", "{", { about: "本文より先に 404" }),
    ...each("PUT", "/api/tasks/shared", { title: "変えた" }),
    ...each("PATCH", "/api/tasks/shared", { assigneeId: "outsider" }, { about: "部外者に渡す" }),
    ...each("PATCH", "/api/tasks/shared", { assigneeId: "member" }, { about: "一員に渡す" }),
    ...each("PATCH", "/api/tasks/mine", { teamId: "other" }, { about: "別のチームへ" }),
    ...["mine", "shared", "hidden", "foreign", "missing"].flatMap(id => each("PATCH", `/api/tasks/${id}/lane`, { lane: "backlog" })),
    ...each("PATCH", "/api/tasks/shared/lane", "{", { about: "壊れた JSON" }),
    ...each("POST", "/api/tasks/categories", who => ({ name: `${who} の分類` })),
    ...each("DELETE", `/api/tasks/categories/${encodeURIComponent("一員 の分類")}`),
    ...each("GET", "/api/tasks/categories", undefined, { about: "あと" }),

    // ─── 拡張データ ───
    ...["mine", "shared", "hidden", "missing"].flatMap(id => each("POST", "/api/comments", who => ({ targetType: "task", targetId: id, body: `${who} の声` }), { differs: noTable })),
    as("一員", "コメント", "POST", "/api/comments", { targetType: "task", targetId: "shared", body: "直す前" }, { differs: noTable, save: { comment: "id" } }),
    ...each("PATCH", "/api/comments/{{comment}}", { body: "直した" }, { differs: noTable }),
    ...each("GET", "/api/comments/task/shared", undefined, { about: "あと", differs: noTable }),
    ...each("DELETE", "/api/comments/{{comment}}", undefined, { differs: noTable }),
    ...["shared", "hidden"].flatMap(id => each("POST", "/api/links", { fromType: "task", fromId: "given", toType: "task", toId: id, linkType: "relates_to" }, { differs: noTable })),
    as("管理者", "見えないタスクとのつながり", "POST", "/api/links", { fromType: "task", fromId: "mine", toType: "task", toId: "hidden", linkType: "blocks" }, { differs: noTable, save: { link: "id" } }),
    ...each("GET", "/api/links/task/shared", undefined, { about: "あと", differs: noTable }),
    ...each("DELETE", "/api/links/{{link}}", undefined, { only: ["匿名", "一員", "部外者", "管理者", "リーダー"], differs: noTable }),
    ...["mine", "hidden", "missing"].flatMap(id => each("PUT", `/api/custom-fields/mod/state/task/${id}`, { value: "x" })),
    ...each("PUT", "/api/custom-fields/mod/state/task/shared", "{", { about: "壊れた JSON" }),
    ...["mine", "hidden", "missing"].flatMap(id => each("DELETE", `/api/custom-fields/mod/state/task/${id}`, undefined, { differs: noTable })),

    // ─── チームと計画 ───
    ...each("PUT", `${team}/members/outsider`, { role: "member" }, { only: ["匿名", "一員", "リーダー", "部外者"] }),
    as("管理者", "一員に加える", "PUT", `${team}/members/newcomer`, { role: "member" }),
    as("管理者", "無いチームに加える", "PUT", "/api/teams/missing/members/newcomer", { role: "member" }),
    ...each("DELETE", `${team}/members/newcomer`),
    ...["team", "missing"].flatMap(id => each("PATCH", `/api/teams/${id}/settings`, { sprint_length_days: 14 })),
    ...each("PATCH", `${team}/settings`, "{", { about: "壊れた JSON" }),
    ...each("POST", `${team}/planning/sprints`, who => ({ name: `${who} の計画`, goal: "g", startsOn: who === "管理者" ? "2027-02-01" : "2027-01-04",
      endsOn: who === "管理者" ? "2027-02-07" : "2027-01-10", bufferEndsOn: who === "管理者" ? "2027-02-09" : "2027-01-12", cadenceDays: 7 }), { only: ["匿名", "一員", "部外者", "管理者"] }),
    as("リーダー", "スプリントを作る", "POST", `${team}/planning/sprints`,
      { name: "S", goal: "g", startsOn: "2027-01-04", endsOn: "2027-01-10", bufferEndsOn: "2027-01-12", cadenceDays: 7 }, { save: { sprint: "sprint.id" } }),
    as("リーダー", "無いチームに作る", "POST", "/api/teams/missing/planning/sprints", { name: "S", goal: "g", startsOn: "2027-01-04", endsOn: "2027-01-10", bufferEndsOn: "2027-01-12" }),
    as("リーダー", "担当のいるタスク", "POST", "/api/tasks", { title: "割り当てる", teamId: "team", lane: "backlog", assigneeId: "member" }, { save: { a: "task.id" } }),
    as("リーダー", "自分のタスク", "POST", "/api/tasks", { title: "並べる", teamId: "team", lane: "backlog", assigneeId: "leader" }, { save: { b: "task.id" } }),
    ...each("PATCH", `${team}/planning/sprints/{{sprint}}`, { action: "assign", revision: 0, taskId: "{{a}}", reason: "r" }),
    ...each("GET", `${team}/planning/sprints/{{sprint}}/history`),
    ...each("PUT", `${team}/planning/order`, { taskIds: [] }),
    as("リーダー", "もう 1 つのタスク", "POST", "/api/tasks", { title: "束ねる", teamId: "team", lane: "backlog", assigneeId: "leader" }, { save: { c: "task.id" } }),
    as("リーダー", "束ねる前の計画", "GET", `${team}/planning`, undefined,
      { volatile: ["tasks.*.fingerprint", "backlog.*.fingerprint"], save: { t0: "tasks.0.id", f0: "tasks.0.fingerprint", t1: "tasks.1.id", f1: "tasks.1.fingerprint" } }),
    ...each("POST", `${team}/planning/groups`, { name: "まとまり", reason: "r", tasks: [{ id: "{{b}}", fingerprint: "古い" }, { id: "{{c}}", fingerprint: "古い" }] }),
    as("リーダー", "束ねる", "POST", `${team}/planning/groups`, { name: "まとまり", reason: "r", tasks: [{ id: "{{t0}}", fingerprint: "{{f0}}" }, { id: "{{t1}}", fingerprint: "{{f1}}" }] }),
    ...each("DELETE", `${team}/planning/groups/missing`),
    ...each("GET", "/api/tasks?view=current_sprint&team_id=team", undefined, { about: "あと" }),
    ...each("GET", `${team}/planning`, undefined, { about: "あと", volatile: ["tasks.*.fingerprint", "backlog.*.fingerprint"] }),

    // ─── グループ ───
    ...each("POST", "/api/groups/group/events", who => ({ title: `${who} の予定`, date: "2027-01-05" })),
    as("一員", "予定", "POST", "/api/groups/group/events", { title: "E", date: "2027-01-06" }, { save: { event: "event.id" } }),
    ...each("PUT", "/api/groups/group/events/{{event}}", who => ({ title: `${who} が直した` })),
    ...each("DELETE", "/api/groups/group/events/{{event}}", undefined, { only: ["匿名", "部外者", "管理者", "リーダー"] }),
    ...each("POST", "/api/groups/group/schedules", who => ({ title: `${who} の時間割`, day: 1, period: 2 })),
    ...each("GET", "/api/groups/group/events", undefined, { about: "あと" }),

    // ─── PM ───
    ...each("PUT", "/api/pm/projects/pm", who => ({ name: `${who} の名前` })),
    as("一員", "トークンを入れる", "PUT", "/api/pm/projects/pm", { sourceConfig: { owner: "o", repo: "r", token: "fixture-only" } }),
    ...each("PUT", "/api/pm/projects/pm/reminders", { deadlineWarningDays: 3, dailyCheckEnabled: true, dailyCheckTime: "08:00", overdueCheckEnabled: false }),
    ...each("POST", "/api/pm/projects/pm/reminders/test"),
    ...each("POST", "/api/pm/tasks/pt/validate"),
    ...each("POST", "/api/pm/conflicts/missing/resolve", { resolution: "keep_local" }),

    ...["mine", "shared", "hidden", "missing"].flatMap(id => each("DELETE", `/api/tasks/${id}`)),
    { name: "登録の無い利用者のタスク", method: "POST", path: "/api/tasks", headers: bearer("stranger"), body: { title: "x" } },
    { name: "登録の無い利用者", path: "/api/auth/me", headers: bearer("stranger") },
    { name: "登録のあとのタスク", method: "POST", path: "/api/tasks", headers: bearer("stranger"), body: { title: "x" } },
  ],
  tables: ["team_members", "sprints", "sprint_changes", "backlog_groups", "SELECT group_id, position, count(*) FROM backlog_placements GROUP BY 1, 2 ORDER BY 1, 2", "group_events", "group_schedules", "team_refs",
    { query: "pm_projects", volatile: ["source_config.token"] }, "SELECT id, major FROM users ORDER BY id",
    "SELECT title, status, lane, owner_id, assignee_id, team_id, source_ref, sprint_id, requirements FROM tasks ORDER BY title",
    "SELECT user_id, key, value FROM user_preferences ORDER BY user_id, key"],
};
