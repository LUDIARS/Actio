// 1 分ごとの定期処理の、起動時の 1 回。期限の来た同期、リマインダー、LLM マージ 1 件。
import { at, github, model, notion, pmEnv, project, tables, users } from "../areas/pm/parity/mocks.mjs";

const config = { owner: "o", repo: "r", token: "fixture-only" };
const late = { synced: null, reminders: { dailyCheckTime: "00:00", deadlineWarningDays: 30 } };
const day = offset => new Date(Date.now() + offset * 86_400_000).toISOString().slice(0, 10);
const task = (id, owner, due, status = "open") => `INSERT INTO pm_tasks(id, project_id, external_id, title, status, assignees, labels, blocked_by, due_date, created_at, updated_at)
  VALUES ('${id}', '${owner}', '${id}', '題 ${id}', '${status}', '[]', '[]', '[]', ${due ? `'${due}'` : "NULL"}, '${at}', '${at}');`;
const conflict = (id, resolution, created) => `INSERT INTO pm_conflicts(id, task_id, project_id, local_version, external_version, base_version, resolution, status, created_at_text)
  VALUES ('${id}', 'a1', 'a-quiet', '{"title":"t","description":"内"}', '{"title":"t","description":"外"}', '{"title":"t"}', '${resolution}', 'pending', '${created}');`;
export default {
  env: { ...pmEnv, ACTIO_BACKGROUND_JOBS: "1", ACTIO_INTAKE_LLM_MODEL: "m", ACTIO_INTAKE_LLM_KEY: "fixture-only" },
  mocks: { ACTIO_PM_GITHUB_API_URL: github(), ACTIO_PM_NOTION_API_URL: notion(), ACTIO_INTAKE_LLM_URL: model() },
  seed: users
    // 同期は期限前。リマインダーだけが動く。
    + project("a-quiet", "github", config, "actio-local", { reminders: late.reminders })
    + task("a1", "a-quiet", day(0)) + task("a2", "a-quiet", day(30)) + task("a3", "a-quiet", day(31)) + task("a4", "a-quiet", day(-1))
    + task("a5", "a-quiet", day(-1), "closed") + task("a6", "a-quiet", null)
    // 失敗してもほかのプロジェクトを止めない。
    + project("b-denied", "github", { ...config, repo: "none" }, "actio-local", late)
    + project("c-due", "github", config, "actio-local", { synced: "2026-12-01T00:00:00.000Z" })
    + project("d-notion", "notion", { databaseId: "db-1", token: "fixture-only" }, "actio-local", { ...late, reminders: { dailyCheckTime: "00:00", dailyCheckEnabled: false, overdueCheckEnabled: false } })
    + task("d1", "d-notion", day(-1))
    + project("e-off", "github", config, "actio-local", { synced: null, minutes: 0 })
    + conflict("k1", "manual", "2026-12-01T00:00:00Z") + conflict("k2", "claude_merge", "2026-12-03T00:00:00Z") + conflict("k3", "claude_merge", "2026-12-02T00:00:00Z"),
  // 周期の結果は行と外部への要求で比べる。REST の要求を挟むと、外部への要求の順が周期と前後する。
  steps: [{ path: "/api/health/live", ignoreBody: true }],
  settleMs: 3000,
  // 通知を積んだあと、同じ起動時の配送 (task-notify) がその行に触るかどうかは、2 つの処理の速さで決まる。配送は team_notify で比べる。
  tables: [...tables.slice(0, -1), `SELECT n.id, n.task_id, n.team_id, n.event, n.channel, n.dedupe_key, n.payload, n.created_at, t.external_id
    FROM task_notifications n LEFT JOIN pm_tasks t ON t.id = n.task_id WHERE n.event LIKE 'pm.%'`],
};
