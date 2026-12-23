// 担当 05: タスクの期限の読み方。ACTIO_PARITY_TZ=Asia/Tokyo でも流す。
// DB のセッションの TZ は、応答にも保存する値にも影響してはいけないので、どちらの写しも日本時間にしておく。
const at = "2026-12-01T00:00:00Z";
const deadlines = [
  1798675200, 0, -1, 1798675200000, 1798675200.5, true, "", "1798675200", "2026",
  "2026-12-31", "2026-12", "2026-02-30", "2026-12-32", "2026-12-31T18:00", "2026-12-31T18:00:05.999", "2026-12-31 18:00", "2026-1-5",
  "2026/12/31", "2026-12-31T24:00", "2026-12-31T18:00Z", "2026-12-31T18:00:05.999Z", "2026-12-31T18:00+09:00", "2026-12-31T18:00-0530",
  "2026-12-31T18:00:60Z", "infinity", "tomorrow",
];
const show = value => JSON.stringify(value);
export default {
  seed: `
    DO $$ BEGIN EXECUTE format('ALTER DATABASE %I SET timezone TO ''Asia/Tokyo''', current_database()); END $$;
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at) VALUES ('team', 'team', 'Team', '{}', '{}', '${at}');
    INSERT INTO team_members(team_id, user_id, role) VALUES ('team', 'actio-local', 'leader');
    INSERT INTO tasks(id, owner_id, title, status, creator_type, deadline, created_at, updated_at) VALUES
      ('ai', 'actio-local', 'AI が作った', 'open', 'ai', '2026-12-31T09:00:00', '${at}', '${at}'),
      ('person', 'actio-local', '個人', 'open', 'human', NULL, '${at}', '${at}');
    INSERT INTO tasks(id, owner_id, assignee_id, team_id, lane, title, status, created_at, updated_at) VALUES
      ('lane', 'actio-local', 'actio-local', 'team', 'daily', 'チーム', 'open', '${at}', '${at}');`,
  steps: [
    ...deadlines.map((deadline, index) => ({ name: `作成 ${show(deadline)}`, method: "POST", path: "/api/tasks", body: { title: `作成 ${index}`, deadline } })),
    { name: "作成 due_at", method: "POST", path: "/api/tasks", body: { title: "due_at", deadline: null, due_at: "2026-12-31" } },
    ...deadlines.map(deadline => ({ name: `更新 ${show(deadline)}`, method: "PATCH", path: "/api/tasks/person", body: { deadline } })),
    { name: "同じ時刻なら AI が作ったまま", method: "PATCH", path: "/api/tasks/ai", body: { deadline: "2026-12-31T18:00:00.700+09:00" } },
    { name: "違う時刻なら人のものになる", method: "PATCH", path: "/api/tasks/ai", body: { deadline: 1798675200 } },
    { name: "消す", method: "PATCH", path: "/api/tasks/person", body: { deadline: null, due_at: 0 } },
    { name: "レーン 断る", method: "PATCH", path: "/api/tasks/lane/lane", body: { lane: "backlog", deadline: "tomorrow" } },
    { name: "レーン 真偽値", method: "PATCH", path: "/api/tasks/lane/lane", body: { lane: "backlog", deadline: false } },
    { name: "レーン 日付だけ", method: "PATCH", path: "/api/tasks/lane/lane", body: { lane: "backlog", deadline: "2026-12-31" } },
  ],
  tables: ["tasks"],
};
