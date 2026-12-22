// 担当 05: AI メンバーの登録と削除、責任者が AI メンバーのときの作業者、AI だけに宛てた通知、PUT でのタスク更新。
const at = "2026-12-01T00:00:00Z";
const members = "/api/teams/team/members";
const ai = "/api/teams/team/ai-members";
const templates = "/v1/delegation/templates/";
// Cc を確かめられないときは、どちらも 502 で断る。
const unverified = "template を確かめられないときの決まった 502";
const answers = {
  dots: { json: { template: { call_name: "dots", title: "Dots" } } },
  "3f0c8a8e-0000-4000-8000-000000000001": { json: { template: { call_name: "studio/kaya@v1.2_x", title: 3 } } },
  "studio/kaya": { json: { template: { call_name: "studio/kaya" } } },
  gone: { status: 404, json: { error: "none" } },
  broken: { status: 500, json: {} },
  odd: { json: { template: { call_name: "bad name", title: "x" } } },
  text: { text: "not json" },
  empty: { json: null },
};
const task = (name, body, save) => ({ name, method: "POST", path: "/api/tasks", body: { teamId: "team", lane: "backlog", ...body }, save });
const change = (name, body, id = "{{task}}") => ({ name, method: "PUT", path: `/api/tasks/${id}`, body });
export default {
  mocks: { CONCORDIA_URL: call => call.path.startsWith(templates)
    ? answers[decodeURIComponent(call.path.slice(templates.length))] ?? { status: 404, json: {} } : { status: 404, json: {} } },
  calls: call => call.path.startsWith(templates) ? call : null,
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}'), ('other', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at) VALUES ('team', 'team', 'Team', '{}', '{}', '${at}');
    INSERT INTO team_members(team_id, user_id, role) VALUES ('team', 'ai:dots', 'leader'), ('team', 'other', 'member');
    INSERT INTO tasks(id, owner_id, assignee_id, title, status, created_at, updated_at) VALUES
      ('foreign', 'other', 'other', 'よその人', 'open', '${at}', '${at}'),
      ('personal', 'actio-local', NULL, '個人', 'open', '${at}', '${at}'),
      ('mine', 'other', 'actio-local', '頼まれた', 'open', '${at}', '${at}');`,
  steps: [
    // Node は並びを決めていない。C++ は利用者 ID の順なので、並びが一致する登録前に比べ、登録後は下の表で比べる。
    { path: members },
    { name: "登録で役割が ai になる", method: "PUT", path: `${ai}/dots` },
    { name: "UUID で引く", method: "PUT", path: `${ai}/3f0c8a8e-0000-4000-8000-000000000001` },
    { name: "区切りを含む名前", method: "PUT", path: `${ai}/studio%2Fkaya` },
    { name: "Cc に無い", method: "PUT", path: `${ai}/gone` },
    { name: "Cc の 500", method: "PUT", path: `${ai}/broken`, fails: unverified },
    { name: "使えない call_name", method: "PUT", path: `${ai}/odd`, fails: unverified },
    { name: "JSON でない", method: "PUT", path: `${ai}/text`, fails: unverified },
    { name: "本文が null", method: "PUT", path: `${ai}/empty`, fails: unverified },
    { name: "名前の形", method: "PUT", path: `${ai}/a%20b` },
    { name: "長い名前", method: "PUT", path: `${ai}/${"a".repeat(121)}` },
    { name: "無いチーム", method: "PUT", path: "/api/teams/missing/ai-members/dots" },
    { path: "/api/teams/memberships/ai%3Adots" },
    { name: "人間の経路で付ける", method: "PUT", path: `${members}/ai%3Adots`, body: { role: "leader" } },
    { name: "人間の経路で外す", method: "DELETE", path: `${members}/ai:dots` },

    task("AI が責任者", { title: "委託", assigneeId: "ai:dots" }, { task: "task.id" }),
    task("人間を明示", { title: "x", assigneeId: "ai:dots", executorType: "human" }),
    task("別の AI を明示", { title: "x", assigneeId: "ai:dots", executor_type: "ai", ai_executor: "other" }),
    task("同じ AI を明示", { title: "明示", assigneeId: "ai:studio/kaya", executorType: "ai", aiExecutor: "studio/kaya" }),
    task("登録の無い AI", { title: "x", assigneeId: "ai:nobody" }),
    task("人間が責任者の AI 作業", { title: "手元の AI", assigneeId: "other", executorType: "ai", aiExecutor: "dots" }, { hands: "task.id" }),
    { name: "個人タスクはそろえない", method: "POST", path: "/api/tasks", body: { title: "個人の AI", assigneeId: "ai:dots" } },

    change("題だけ", { title: "委託 2" }),
    change("優先度を上げる", { priority: "critical" }),
    change("人間へ戻す", { assigneeId: "other" }),
    change("AI へ渡す", { assigneeId: "ai:dots" }),
    change("人間を明示して更新", { executor_type: "human" }),
    change("AI の名前を消す", { aiExecutor: null }),
    change("戻すときに作業者を明示", { assigneeId: "actio-local", executorType: "ai", aiExecutor: "dots" }),
    change("完了", { status: "done" }),
    change("作業者を残す", { assigneeId: "actio-local" }, "{{hands}}"),

    change("個人タスク", { status: "done", details: "本文" }, "personal"),
    change("頼まれたタスク", { status: "in_progress" }, "mine"),
    change("他人のタスク", { title: "x" }, "foreign"),
    change("無いタスク", { title: "x" }, "missing"),
    change("壊れた JSON", "{"),
    change("無いタスクと壊れた JSON", "{", "missing"),
    change("他人のタスクと壊れた JSON", "{", "foreign"),
    { path: "/api/tasks/notifications" },
    { path: "/api/tasks/notifications?status=nope" },

    { name: "削除", method: "DELETE", path: `${ai}/dots` },
    { name: "区切りを含む名前の削除", method: "DELETE", path: `${ai}/studio%2Fkaya` },
    { name: "二度目の削除", method: "DELETE", path: `${ai}/dots` },
    { name: "削除の名前の形", method: "DELETE", path: `${ai}/a%20b` },
    { name: "無いチームの削除", method: "DELETE", path: "/api/teams/missing/ai-members/dots" },
  ],
  tables: ["team_members",
    "SELECT t.title AS task, n.event, n.channel, n.payload, n.status <> 'skipped' AS queued, CASE WHEN n.status = 'skipped' THEN n.last_error END AS reason, regexp_replace(n.dedupe_key, '[0-9a-f-]{36}', '') AS key FROM task_notifications n LEFT JOIN tasks t ON t.id = n.task_id ORDER BY n.created_at, n.event",
    "SELECT title, status, assignee_id, executor_type, ai_executor FROM tasks ORDER BY title"],
};
