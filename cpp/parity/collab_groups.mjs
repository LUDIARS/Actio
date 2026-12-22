// グループの残り 10 経路と WebSocket コマンド。確認の順番が経路ごとに違うので、組み合わせを 1 つずつ送る。
const at = "2026-12-01T00:00:00Z";
const later = "2026-12-02T00:00:00Z";
const last = "2026-12-03T00:00:00Z";
const groups = "/api/groups";
// PostgreSQL の宣言 (src/db/dialects/postgres.ts) に groups.enabled_modules が無く、Node の UPDATE は SET が空になって構文エラーになる。
const noColumn = "Node は PostgreSQL に groups.enabled_modules が無く、必ず 500";
export default {
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}'), ('other', '${later}', '${at}'), ('guest', '${last}', '${at}')
      ON CONFLICT (id) DO UPDATE SET created_at = excluded.created_at;
    INSERT INTO groups(id, name, description, created_by, created_at) VALUES
      ('led', 'Led', 'd', 'other', '${at}'), ('joined', 'Joined', NULL, 'other', '${at}'),
      ('foreign', 'Foreign', NULL, 'other', '${at}'), ('open', 'Open', NULL, 'other', '${at}');
    INSERT INTO group_members(id, group_id, user_id, role, joined_at) VALUES
      ('m1', 'led', 'actio-local', 'leader', '${at}'), ('m2', 'led', 'other', 'owner', '${at}'),
      ('m3', 'joined', 'actio-local', 'member', '${later}'), ('m4', 'foreign', 'other', 'owner', '${at}'),
      ('m5', 'joined', 'other', 'owner', '${at}');
    INSERT INTO group_schedules(id, group_id, title, day, period, created_by, created_at)
      VALUES ('s1', 'led', 'S', 1, 2, 'other', '${at}');
    INSERT INTO group_events(id, group_id, title, date, created_by, created_at)
      VALUES ('e1', 'led', 'E', '2027-01-05', 'other', '${at}');`,
  steps: [
    { path: `${groups}/my` },
    { path: `${groups}/led` },
    { name: "無いグループの詳細", path: `${groups}/missing` },
    { name: "所属しないグループの詳細", path: `${groups}/foreign` },
    { path: `${groups}/users/search` },

    { name: "作成", method: "POST", path: groups, body: { name: "New", description: "" }, save: { group: "groupId" } },
    { name: "名前なしの作成", method: "POST", path: groups, body: { name: "" } },
    { name: "壊れた JSON の作成", method: "POST", path: groups, body: "{" },
    { path: `${groups}/{{group}}` },

    { name: "参加", method: "POST", path: `${groups}/open/join` },
    { name: "二重の参加", method: "POST", path: `${groups}/open/join` },
    { name: "無いグループへの参加", method: "POST", path: `${groups}/missing/join` },
    { name: "脱退", method: "POST", path: `${groups}/open/leave` },
    { name: "所属しないグループからの脱退", method: "POST", path: `${groups}/open/leave` },
    { name: "無いグループからの脱退", method: "POST", path: `${groups}/missing/leave` },

    { name: "招待", method: "POST", path: `${groups}/led/invite`, body: { userId: "guest" } },
    { name: "既に所属", method: "POST", path: `${groups}/led/invite`, body: { userId: "guest" } },
    { name: "無い利用者の招待", method: "POST", path: `${groups}/led/invite`, body: { userId: "nobody" } },
    { name: "利用者なしの招待", method: "POST", path: `${groups}/led/invite`, body: {} },
    { name: "壊れた JSON の招待", method: "POST", path: `${groups}/led/invite`, body: "{" },
    { name: "役割不足の招待は本文より先", method: "POST", path: `${groups}/joined/invite`, body: "{" },
    { name: "無いグループの招待は権限より先", method: "POST", path: `${groups}/missing/invite`, body: "{" },

    { name: "役割変更", method: "PUT", path: `${groups}/led/members/guest/role`, body: { role: "leader" } },
    { name: "誤った役割は対象の確認より先", method: "PUT", path: `${groups}/led/members/nobody/role`, body: { role: "owner" } },
    { name: "無い対象", method: "PUT", path: `${groups}/led/members/nobody/role`, body: { role: "member" } },
    { name: "owner は変えられない", method: "PUT", path: `${groups}/led/members/other/role`, body: { role: "member" } },
    { name: "役割不足の役割変更", method: "PUT", path: `${groups}/joined/members/other/role`, body: "{" },
    { name: "無いグループの役割変更", method: "PUT", path: `${groups}/missing/members/other/role`, body: "{" },

    { path: `${groups}/led/modules` },
    { name: "無いグループのモジュールは所属で落ちる", path: `${groups}/missing/modules` },
    { name: "モジュール変更", method: "PUT", path: `${groups}/led/modules`, body: { enabledModules: ["pm", "voting"] }, ignoreBody: true, fails: noColumn },
    { name: "空のモジュール変更", method: "PUT", path: `${groups}/led/modules`, body: { enabledModules: [] }, ignoreBody: true, fails: noColumn },
    { name: "無い ID のモジュール変更", method: "PUT", path: `${groups}/led/modules`, body: { enabledModules: ["pm", "x", "y"] } },
    { name: "配列でないモジュール変更", method: "PUT", path: `${groups}/led/modules`, body: { enabledModules: "pm" } },
    { name: "役割不足のモジュール変更", method: "PUT", path: `${groups}/joined/modules`, body: "{" },
    { path: `${groups}/led/modules` },

    { ws: "connect", volatile: ["session_id"] },
    { ws: "group.create", payload: { name: "W" } },
    { ws: "group.create", payload: {} },
    { ws: "group.join", payload: { groupId: "open" } },
    { ws: "group.join", payload: { groupId: "open" } },
    { ws: "group.join", payload: { groupId: "missing" } },
    { ws: "group.join", payload: {} },
    { ws: "group.leave", payload: { groupId: "open" } },
    { ws: "group.leave", payload: { groupId: "open" } },
    { ws: "group.leave", payload: {} },
    { ws: "group.create_schedule", payload: { groupId: "led", title: "S2", day: 1, period: 3 } },
    { ws: "group.create_event", payload: { groupId: "led", title: "E2", date: "2027-01-06" }, save: { event: "payload.event.id" } },
    { ws: "group.update_event", payload: { groupId: "led", eventId: "{{event}}", title: "E3" } },
    { ws: "group.delete_event", payload: { groupId: "led", eventId: "{{event}}" } },
  ],
  tables: ["groups", "group_members", "group_schedules", "group_events"],
};
