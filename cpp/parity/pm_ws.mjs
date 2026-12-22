// PM の WebSocket コマンド。成功と、文がそのまま利用者に見える失敗を比べる。
import { github, notion, pmEnv, project, tables, users } from "../areas/pm/parity/mocks.mjs";

const config = { owner: "o", repo: "r", token: "fixture-only" };
const call = (action, payload, extra = {}) => ({ ws: `pm.${action}`, payload, ...extra });
export default {
  env: pmEnv,
  mocks: { ACTIO_PM_GITHUB_API_URL: github(), ACTIO_PM_NOTION_API_URL: notion() },
  seed: users + project("theirs", "github", config, "other") + project("odd", "jira", {}) + project("slow", "notion", { databaseId: "slow", token: "fixture-only" }) + `
    INSERT INTO pm_tasks(id, project_id, external_id, title, description, status, assignees, labels, blocked_by, created_at, updated_at)
      VALUES ('task', 'theirs', '4', 'T', '本文', 'open', '["a"]', '["x"]', '[]', '2026-12-01', '2026-12-01'),
        ('task2', 'theirs', '2', '二つ目', NULL, 'open', '[]', '[]', '[]', '2026-12-01', '2026-12-01');
    INSERT INTO pm_conflicts(id, task_id, project_id, local_version, external_version, base_version, resolution, status, created_at_text)
      SELECT id, 'task2', 'theirs', '{"title":"内","status":"open"}', '{"title":"外","status":"review","labels":["e"]}', '{"title":"元","status":"open"}', 'claude_merge', 'pending', '2026-12-01T00:00:00Z'
      FROM unnest(ARRAY['c1', 'c2', 'c3']) AS id;`,
  steps: [
    call("create_project", { name: "W", source: "github", sourceConfig: config, syncIntervalMinutes: 30 }, { save: { p: "payload.id" } }),
    call("create_project", { source: "github", sourceConfig: config }),
    call("create_project", { name: "", source: "github", sourceConfig: config }),
    call("create_project", { name: "W", source: "jira", sourceConfig: config }),
    call("create_project", { name: "W", source: "github" }),
    call("create_project", { name: "W", source: "github", sourceConfig: { owner: "o", repo: "bad/name", token: "x" } }),
    call("create_project", { name: "W", source: "github", sourceConfig: { owner: "o", repo: "r" } }),
    call("create_project", { name: "W", source: "github", sourceConfig: { ...config, extra: 1 } }),
    call("create_project", { name: "W", source: "github", sourceConfig: config, syncIntervalMinutes: 0 }),
    call("create_project", { name: "N", source: "notion", sourceConfig: { databaseId: "db-1", token: "fixture-only" } }),
    call("update_project", { id: "{{p}}", name: "W2", syncIntervalMinutes: 1440 }),
    call("update_project", { id: "{{p}}", name: "", sourceConfig: { owner: "o2", repo: "r2" } }),
    call("update_project", { id: "{{p}}", syncIntervalMinutes: "5" }),
    call("update_project", { id: "missing" }),
    call("update_project", { id: "odd", name: "x" }),
    call("update_project", {}),
    call("sync", { id: "theirs" }),
    call("sync", { id: "odd" }),
    call("sync", { id: "missing" }),
    call("sync", {}),
    call("update_task", { taskId: "task", title: "", description: 5, status: "review", priority: "low", assignees: ["b", 1], labels: "x", dueDate: "いつか", estimatedHours: "3", blockedBy: [] }),
    // 応答後の検証が終わるのを待つ (Notion の代役がゆっくり答える)。
    call("sync", { id: "slow" }),
    call("update_task", { taskId: "task", title: "T2", description: "新", dueDate: null, estimatedHours: 2.25 }),
    call("update_task", { taskId: "task", status: "done" }),
    call("update_task", { taskId: "task", status: null }),
    call("update_task", { taskId: "task", priority: "urgent" }),
    call("update_task", { taskId: "missing", status: "done" }),
    call("update_task", {}),
    call("validate_task", { taskId: "task" }),
    call("validate_task", { taskId: "missing" }),
    call("validate_task", {}),
    call("resolve_conflict", {}),
    call("resolve_conflict", { conflictId: "c1", resolution: "claude_merge" }),
    call("resolve_conflict", { conflictId: "c1", resolution: "manual" }),
    call("resolve_conflict", { conflictId: "c1", resolution: "manual", resolvedData: "x" }),
    call("resolve_conflict", { conflictId: "c1", resolution: "manual", resolvedData: { status: "done" } }),
    call("resolve_conflict", { conflictId: "missing", resolution: "manual", resolvedData: "x" }),
    call("resolve_conflict", { conflictId: "c1", resolution: "manual", resolvedData: { description: "両方" } }),
    call("resolve_conflict", { conflictId: "c1", resolution: "keep_local" }),
    call("resolve_conflict", { conflictId: "c2", resolution: "keep_local" }),
    call("resolve_conflict", { conflictId: "c3", resolution: "force_external", resolvedData: 1 }),
    call("delete_project", { id: "missing" }),
    call("delete_project", {}),
    call("delete_project", { id: "{{p}}" }),
    call("unknown", {}),
  ],
  settleMs: 700,
  tables,
};
