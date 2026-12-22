// 計画の一覧の指紋と時刻。Node は DB の時刻の文字列のままハッシュし、UTC として秒に直す。
// ID と時刻を固定して、指紋そのものを比べる (migrated は時刻が毎回変わるので伏せている)。
const at = "2026-12-01T00:00:00Z";
const plan = "/api/teams/team/planning";
const task = (id, columns, values) => `INSERT INTO tasks(id, owner_id, title, team_id, lane, project_id, created_at, updated_at${columns})
  VALUES ('${id}', 'actio-local', 'タスク ${id}', 'team', 'backlog', 'At', '2026-11-0${id.length}', '2026-11-02 03:04:05.6'${values});`;
export default {
  env: { TZ: "Asia/Tokyo" },
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at) VALUES ('team', 'team', 'Team', '{}', '{}', '${at}');
    ${task("a", ", deadline, slack_days, estimated_minutes", ", '2026-12-31 23:59:59.123456', 0.000001, 90")}
    ${task("bb", ", deadline, blocked_by", ", '2026-12-31 15:00:00', '[\"a\"]'")}
    ${task("ccc", "", "")}
    ${task("dddd", ", deadline", ", 'infinity'")}
    INSERT INTO sprints(id, team_id, name, goal, starts_on, ends_on, original_ends_on, cadence_days, buffer_ends_on, status, revision, created_by, created_at)
      VALUES ('s1', 'team', 'S1', 'g', '2026-12-20', '2026-12-31', '2026-12-31', 12, '2027-01-02', 'planned', 0, 'actio-local', '${at}');
    UPDATE tasks SET sprint_id = 's1' WHERE id IN ('a', 'bb');`,
  steps: [
    { path: plan, save: { a: "tasks.0.fingerprint", b: "tasks.1.fingerprint" } },
    { name: "一覧の指紋でグループ作成", method: "POST", path: `${plan}/groups`,
      body: { name: "G", reason: "r", tasks: [{ id: "a", fingerprint: "{{a}}" }, { id: "bb", fingerprint: "{{b}}" }] } },
    { name: "古い指紋", method: "POST", path: `${plan}/groups`,
      body: { name: "G", reason: "r", tasks: [{ id: "a", fingerprint: "{{a}}" }, { id: "bb", fingerprint: "{{b}}" }] } },
  ],
  tables: ["backlog_placements"],
};
