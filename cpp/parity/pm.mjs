// PM の同期・コンフリクト・検証・分析を REST で通す。GitHub・Notion・LLM は代役。
import { github, model, notion, pmEnv, project, tables, users } from "../areas/pm/parity/mocks.mjs";

const g = "/api/pm/projects/{{g}}";
// 応答後の検証 (review への変更) が GitHub を呼び終わるのを待つ。Notion の代役がゆっくり答える。
const wait = { name: "待つ", method: "POST", path: "/api/pm/projects/slow/sync" };
const tokens = ["sourceConfig.token"];
export default {
  env: { ...pmEnv, ACTIO_INTAKE_LLM_MODEL: "m", ACTIO_INTAKE_LLM_KEY: "fixture-only" },
  mocks: { ACTIO_PM_GITHUB_API_URL: github(), ACTIO_PM_NOTION_API_URL: notion(), ACTIO_INTAKE_LLM_URL: model() },
  // huge は 1 回の読み取りの上限 (1,024 行) を超えるプロジェクト。
  // n・denied は暗号化より前の平文トークン。broken は別の鍵で作った暗号文。
  seed: users + project("slow", "notion", { databaseId: "slow", token: "fixture-only" }) + project("n", "notion", { databaseId: "db-1", token: "fixture-only" }) + project("denied", "github", { owner: "o", repo: "none", token: "fixture-only" })
    + project("broken", "github", { owner: "o", repo: "r", token: `enc:v1:${"A".repeat(22)}==:${"A".repeat(16)}:${"A".repeat(22)}==:AAAA` })
    + project("many", "github", { owner: "o", repo: "many", token: "fixture-only" }) + project("moved", "github", { owner: "o", repo: "moved", token: "fixture-only" }) + project("huge", "github", { owner: "o", repo: "none", token: "fixture-only" }) + `
    INSERT INTO pm_tasks(id, project_id, external_id, title, status, assignees, labels, blocked_by, due_date, estimated_hours, created_at, updated_at)
      SELECT 'h' || n, 'huge', n::text, '題 ' || n, CASE WHEN n % 3 = 0 THEN 'closed' ELSE 'open' END, '[]', '["bug"]',
        CASE WHEN n > 1 AND n < 40 THEN jsonb_build_array('h' || n - 1) ELSE '[]' END, '2026-12-01', n % 7, timestamp '2026-11-01' + (n % 20) * interval '1 day', '2026-12-01'
      FROM generate_series(1, 1100) AS n;`,
  steps: [
    { name: "作成", method: "POST", path: "/api/pm/projects", body: { name: "P", source: "github", sourceConfig: { owner: "o", repo: "r", token: "fixture-only" } }, save: { g: "id" }, volatile: tokens },
    { name: "同期前の状態", path: `${g}/sync/status` },
    { name: "空の進捗", path: `${g}/analytics/progress` },
    { name: "1 回目の同期 (作成)", method: "POST", path: `${g}/sync` },
    { name: "同期後の状態", path: `${g}/sync/status` },
    { name: "一覧", path: `${g}/tasks`, save: { t1: "tasks.0.id", t2: "tasks.1.id", t3: "tasks.2.id", t4: "tasks.3.id", t5: "tasks.4.id", t6: "tasks.5.id", t7: "tasks.6.id" } },
    { name: "2 回目の同期 (変化なし)", method: "POST", path: `${g}/sync` },
    { name: "更新 1", method: "PUT", path: "/api/pm/tasks/{{t1}}", body: { description: "内で直した", estimatedHours: 20.5, blockedBy: ["{{t2}}"], unknown: 1 } },
    { name: "更新 2", method: "PUT", path: "/api/pm/tasks/{{t2}}", body: { description: "内の本文", priority: "high" } },
    { name: "更新 3", method: "PUT", path: "/api/pm/tasks/{{t3}}", body: { title: "内 3", dueDate: "2027-01-05", blockedBy: ["{{t1}}"] } },
    { name: "更新 6", method: "PUT", path: "/api/pm/tasks/{{t6}}", body: { title: "内 6", description: null } },
    { name: "更新 7", method: "PUT", path: "/api/pm/tasks/{{t7}}", body: { status: "review", labels: ["x"], assignees: ["dave"], dueDate: null, estimatedHours: null } },
    wait,
    { name: "空の更新", method: "PUT", path: "/api/pm/tasks/{{t5}}", body: {} },
    { name: "入力の誤り", method: "PUT", path: "/api/pm/tasks/{{t1}}", body: { title: "", description: 1, status: "done", priority: null, assignees: "x", labels: ["ok", 2, "x".repeat(201)], dueDate: "2027-1-5", estimatedHours: -1, blockedBy: [null] } },
    { name: "長すぎる入力", method: "PUT", path: "/api/pm/tasks/{{t1}}", body: { title: "あ".repeat(1001), assignees: Array(101).fill("a"), estimatedHours: 10001 } },
    { name: "境界の入力", method: "PUT", path: "/api/pm/tasks/{{t5}}", body: { title: "😀".repeat(500), estimatedHours: 10000 } },
    { name: "配列の本文", method: "PUT", path: "/api/pm/tasks/{{t1}}", body: "[]" },
    { name: "null の本文", method: "PUT", path: "/api/pm/tasks/{{t1}}", body: "null" },
    { name: "壊れた本文", method: "PUT", path: "/api/pm/tasks/{{t1}}", body: "{" },
    { name: "本文より先に 404", method: "PUT", path: "/api/pm/tasks/missing", body: "{" },
    { name: "3 回目の同期 (両側の変更)", method: "POST", path: `${g}/sync` },
    wait,
    { path: `${g}/tasks` },
    { name: "履歴", path: "/api/pm/tasks/{{t1}}/history" },
    { name: "未解決", path: `${g}/conflicts`, save: { c1: "conflicts.0.id", c2: "conflicts.1.id" } },
    { name: "4 回目の同期 (解決待ち)", method: "POST", path: `${g}/sync` },
    { path: `${g}/conflicts` },
    { name: "LLM マージ", method: "POST", path: "/api/pm/conflicts/{{c1}}/auto-merge" },
    { name: "解決済みの LLM マージ", method: "POST", path: "/api/pm/conflicts/{{c1}}/auto-merge" },
    { name: "無いコンフリクト", method: "POST", path: "/api/pm/conflicts/missing/auto-merge" },
    { name: "LLM の応答が不正", method: "POST", path: "/api/pm/conflicts/{{c2}}/auto-merge", differs: "Z1: zod の文言" },
    { name: "人間の解決待ちに戻る", path: `${g}/conflicts` },
    { name: "手動で解決", method: "POST", path: "/api/pm/conflicts/{{c2}}/resolve", body: { resolution: "keep_local" } },
    { name: "5 回目の同期 (書き戻し)", method: "POST", path: `${g}/sync` },
    { path: "/api/pm/tasks/{{t4}}/related-commits" },
    { path: "/api/pm/tasks/{{t4}}/test-coverage" },
    { name: "変更ファイルの無いコミット", path: "/api/pm/tasks/{{t2}}/test-coverage" },
    { name: "コミットなし", path: "/api/pm/tasks/{{t3}}/related-commits" },
    { path: "/api/pm/tasks/missing/related-commits" },
    { path: "/api/pm/tasks/missing/test-coverage" },
    { path: `${g}/analytics/progress` },
    { path: `${g}/analytics/gompertz` },
    { name: "総合レポート", path: `${g}/analytics/report` },
    { name: "総合レポート (キャッシュ)", path: `${g}/analytics/report` },
    { name: "無いプロジェクトの進捗", path: "/api/pm/projects/missing/analytics/progress" },
    { name: "無いプロジェクトの収束", path: "/api/pm/projects/missing/analytics/gompertz" },
    { name: "無いプロジェクトのレポート", path: "/api/pm/projects/missing/analytics/report" },
    { name: "Notion の同期", method: "POST", path: "/api/pm/projects/n/sync" },
    { path: "/api/pm/projects/n/tasks", save: { n1: "tasks.0.id" } },
    { name: "Notion のコミット照会", path: "/api/pm/tasks/{{n1}}/related-commits" },
    { name: "Notion の更新", method: "PUT", path: "/api/pm/tasks/{{n1}}", body: { title: "頁の題 改", status: "review" } },
    { name: "Notion の書き戻し", method: "POST", path: "/api/pm/projects/n/sync" },
    { name: "GitHub が拒否", method: "POST", path: "/api/pm/projects/denied/sync" },
    { name: "拒否のあとの状態", path: "/api/pm/projects/denied/sync/status" },
    { name: "開けないトークン", method: "POST", path: "/api/pm/projects/broken/sync" },
    { name: "130 件の Issue", method: "POST", path: "/api/pm/projects/many/sync" },
    // Node 版は複数の接続で書くので、100 行を超えると物理的な並び (並び順の指定なし) が実行ごとに変わる。
    { path: "/api/pm/projects/many/tasks", ignoreBody: true },
    { path: "/api/pm/projects/many/analytics/progress" },
    ...["tasks", "analytics/critical-path", "analytics/decomposition", "analytics/progress", "analytics/gompertz"].map(view => ({ path: `/api/pm/projects/huge/${view}` })),
    { name: "1,100 件のリマインダー", method: "POST", path: "/api/pm/projects/huge/reminders/test" },
    { name: "改名したリポジトリ", method: "POST", path: "/api/pm/projects/moved/sync" },
    { name: "無いプロジェクトの同期", method: "POST", path: "/api/pm/projects/missing/sync" },
    { path: "/api/pm/projects/missing/sync/status" },
    { name: "無いプロジェクトの削除", method: "DELETE", path: "/api/pm/projects/missing" },
    { name: "削除", method: "DELETE", path: "/api/pm/projects/many" },
    { path: "/api/pm/projects/many" },
    { name: "無い経路", path: "/api/pm/nothing/here" },
    { name: "無いメソッド", method: "PATCH", path: "/api/pm/projects/missing" },
  ],
  settleMs: 700,
  tables,
};
