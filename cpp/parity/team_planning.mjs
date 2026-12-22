// 担当 05: チーム間のスプリント移管と、Cc プロジェクト別のスプリント集計。
const at = "2026-12-01T00:00:00Z";
const url = "/api/teams/planning/sprint-transfers";
const move = (name, body, save) => ({ name, method: "POST", path: url, body: { fromTeamId: "old", toTeamId: "new", ...body }, save });
const refused = (name, body) => ({ name: `入力: ${name}`, method: "POST", path: url, body, differs: "Z1: zod の文言" });
const sprint = (id, team, start, end, status = "planning") =>
  `('${id}', '${team}', 'S ${id}', 'goal ${id}', '${start}', '${end}', '${status}', 600, 'actio-local', '${at}', '${at}', 7, '${end}', '${end}', 3)`;
const task = (id, team, sprintId, extra = "'open', 'At', 30, 'human', NULL, false, NULL") =>
  `('${id}', 'actio-local', '${id}', '${team}', 'backlog', ${sprintId ? `'${sprintId}'` : "NULL"}, ${extra}, '${at}', '${at}')`;
export default {
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at)
      SELECT id, id, 'Team ' || id, '{}', '{}', '${at}' FROM unnest(ARRAY['old','new','busy','auto','split','shared','stray','plan','empty']) AS id;
    INSERT INTO project_refs(code, name, team_ids, synced_at, removed_at) VALUES
      ('At', 'Actio', '["plan","unsynced","empty"]', '${at}', NULL), ('None', 'チームなし', '[]', '${at}', NULL), ('Gone', '消えた', '["plan"]', '${at}', '${at}');
    INSERT INTO sprints(id, team_id, name, goal, starts_on, ends_on, status, capacity_minutes, created_by, created_at, updated_at, cadence_days, original_ends_on, buffer_ends_on, revision) VALUES
      ${[sprint("s1", "old", "2027-01-04", "2027-01-10", "active"), sprint("s2", "old", "2027-01-11", "2027-01-17"),
         sprint("s0", "old", "2026-12-01", "2026-12-07", "closed"), sprint("b1", "busy", "2027-01-10", "2027-01-12"),
         sprint("a1", "auto", "2027-02-01", "2027-02-07"), sprint("p1", "split", "2027-03-01", "2027-03-07"),
         sprint("p2", "new", "2027-03-08", "2027-03-14"), sprint("g1", "shared", "2027-04-01", "2027-04-07"),
         sprint("t1", "stray", "2027-05-01", "2027-05-07"),
         sprint("n2", "plan", "2027-01-18", "2027-01-24"), sprint("n1", "plan", "2027-01-11", "2027-01-17"),
         sprint("now", "plan", "2027-01-04", "2027-01-10", "active"), sprint("was", "plan", "2026-12-01", "2026-12-07", "closed")].join(",\n      ")};
    INSERT INTO tasks(id, owner_id, title, team_id, lane, sprint_id, status, project_id, estimated_minutes, executor_type, ai_executor, is_critical_path, deadline, created_at, updated_at) VALUES
      ${[task("t-b", "old", "s1"), task("t-a", "old", "s2"), task("t-c", "old", "s0", "'done', 'At', 30, 'human', NULL, false, NULL"), task("t-free", "old", null),
         task("g-in", "shared", "g1"), task("g-out", "shared", null), task("stray-task", "old", "t1"),
         task("w1", "plan", "now", "'open', 'At', 30, 'ai', 'dots', true, '2026-12-02T00:00:00Z'"),
         task("w2", "plan", "now", "'in_progress', 'Cc', NULL, 'human', NULL, true, '2099-01-01T00:00:00Z'"),
         task("w3", "plan", "now", "'done', 'At', 45, 'ai', NULL, true, '2026-12-02T00:00:00Z'"),
         task("w4", "plan", "now", "'cancelled', 'At', 500, 'human', NULL, false, NULL"),
         task("w5", "plan", "n1"), task("w6", "plan", null), task("w7", "plan", null, "'open', 'Cc', 5, 'human', NULL, false, NULL"),
         task("w8", "plan", null, "'done', 'At', 5, 'human', NULL, false, NULL")].join(",\n      ")};
    INSERT INTO backlog_groups(id, team_id, name, reason, created_by, created_at) VALUES
      ('grp', 'old', 'G', 'r', 'actio-local', '${at}'), ('grp-free', 'old', 'F', 'r', 'actio-local', '${at}'), ('grp-shared', 'shared', 'S', 'r', 'actio-local', '${at}');
    INSERT INTO backlog_placements(task_id, group_id, position) VALUES ('t-a', 'grp', 1), ('t-b', 'grp', 2), ('t-free', 'grp-free', 3), ('g-in', 'grp-shared', 1), ('g-out', 'grp-shared', 2);
    INSERT INTO sprint_gates(team_id, sprint_id, revision, state_json, next_sprint_id) VALUES ('old', 's1', 1, '{}', 's2'), ('split', 'p1', 1, '{}', 'p2');
    INSERT INTO sprint_gate_history(event_id, team_id, sprint_id, action, reason, phase, revision, created_at, state_json, snapshot_json)
      VALUES ('e1', 'old', 's1', 'approve', 'r', 'plan', 1, '${at}', '{}', '{}'), ('e2', 'new', 's1', 'approve', 'r', 'plan', 1, '${at}', '{}', '{}');
    INSERT INTO sprint_scrum_master_events(id, team_id, sprint_id, action, actor_id, created_at) VALUES ('m1', 'old', 's1', 'a', 'x', '${at}'), ('m2', 'old', NULL, 'a', 'x', '${at}');
    INSERT INTO autonomous_sprint_events(run_id, revision, team_id, sprint_id, action, actor_id, reason, state_json, created_at) VALUES ('r', 1, 'old', 's1', 'a', 'x', 'r', '{}', '${at}');
    INSERT INTO autonomous_sprint_runs(id, team_id, sprint_id, client_id, status, revision, cycle, stalled_after_minutes) VALUES ('r', 'auto', 'a1', 'c', 'paused', 1, 1, 30);`,
  steps: [
    { path: "/api/projects/cc/At/sprints" },
    { path: "/api/projects/cc/None/sprints" },
    { path: "/api/projects/cc/Gone/sprints" },
    { path: "/api/projects/cc/nope/sprints" },
    refused("本文なし", undefined), refused("壊れた JSON", "{"), refused("配列", []), refused("空のチーム", { fromTeamId: " 　", toTeamId: "new" }),
    refused("知らない項目", { fromTeamId: "old", toTeamId: "new", force: true }), refused("文字列の apply", { fromTeamId: "old", toTeamId: "new", apply: "true" }),
    refused("null の apply", { fromTeamId: "old", toTeamId: "new", apply: null }), refused("UUID でない", { fromTeamId: "old", toTeamId: "new", reverseTransferId: "x" }),
    refused("長いチーム", { fromTeamId: "a".repeat(201), toTeamId: "new" }),
    move("同じチーム", { toTeamId: " old " }),
    move("無い移管先", { toTeamId: "missing" }),
    move("無い移管元と移管先", { fromTeamId: "zz", toTeamId: "aa" }),
    move("無い記録", { reverseTransferId: "11111111-1111-4111-8111-111111111111" }),
    move("空のチーム", { fromTeamId: "empty", apply: true }),
    move("期間の重なり", { toTeamId: "busy" }),
    move("自律スプリント", { fromTeamId: "auto" }),
    move("次スプリントが別チーム", { fromTeamId: "split", toTeamId: "empty" }),
    move("対象外のタスクを含むグループ", { fromTeamId: "shared", apply: true }),
    move("チームの違うタスク", { fromTeamId: "stray" }),
    move("下見", { fromTeamId: "　old" }),
    move("実行", { apply: true }, { moved: "transferId" }),
    move("二度目の実行", { apply: true }),
    move("逆操作の向き", { reverseTransferId: "{{moved}}" }),
    move("逆操作の下見", { fromTeamId: "new", toTeamId: "old", reverseTransferId: "{{moved}}" }),
    { name: "対象を変える", method: "PATCH", path: "/api/tasks/t-c", body: { title: "変えても対象は同じ" } },
    move("逆操作", { fromTeamId: "new", toTeamId: "old", reverseTransferId: "{{moved}}", apply: true }, { back: "transferId" }),
    move("二度目の逆操作", { fromTeamId: "new", toTeamId: "old", reverseTransferId: "{{moved}}", apply: true }),
    move("もう一度移す", { apply: true, reverseTransferId: "{{back}}" }, { again: "transferId" }),
    { name: "グループを解く", method: "DELETE", path: "/api/teams/new/planning/groups/grp" },
    move("記録と違う対象", { fromTeamId: "new", toTeamId: "old", reverseTransferId: "{{again}}", apply: true }),
  ],
  tables: ["sprints", "SELECT id, team_id, sprint_id, updated_at FROM tasks ORDER BY id", "backlog_groups", "backlog_placements", "sprint_gates",
    "sprint_gate_history", "sprint_scrum_master_events", "autonomous_sprint_events",
    { query: "SELECT from_team_id, to_team_id, actor_id, moved_ids_json, created_at, reverses_id IS NOT NULL AS reverses FROM sprint_transfers ORDER BY created_at" }],
};
