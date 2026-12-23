// GitHub・Notion・LLM の代役と、PM の suite に共通の設定。
import { fileURLToPath } from "node:url";

export const at = "2026-12-01T00:00:00Z";
export const pmEnv = {
  ACTIO_CONFIG_KEY: "parity-fixture-key-32-characters!!",
  NODE_OPTIONS: `--import ${fileURLToPath(new URL("node-fetch.mjs", import.meta.url))}`,
};
export const users = `INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}'), ('other', '${at}', '${at}') ON CONFLICT DO NOTHING;`;
// 定期処理の対象にならないプロジェクト (次の同期は 2999 年、リマインダーは 23:59)。
export const project = (id, source, config, owner = "actio-local", extra = {}) => {
  const { synced = "2999-01-01T00:00:00.000Z", reminders = { dailyCheckTime: "23:59" }, minutes = 15 } = extra;
  const text = value => value === null ? "NULL" : `'${typeof value === "string" ? value : JSON.stringify(value)}'`;
  return `INSERT INTO pm_projects(id, name, source, source_config, sync_interval_minutes, last_synced_at, reminder_settings, owner_id, created_at, updated_at)
    VALUES ('${id}', '${id} 計画', '${source}', '${JSON.stringify(config)}', ${minutes}, ${text(synced)}, ${text(reminders)}, '${owner}', '${at}', '${at}');`;
};

// 代役は suite ごとに作る。1 つの関数が Node 版と C++ の両方から呼ばれるので、何回目の要求かは送り手ごとに数える。
export function perCaller(handler) {
  const counts = new Map();
  return call => {
    const visit = key => {
      const name = `${call.headers["user-agent"] === "Actio" ? "cpp" : "node"} ${key}`;
      counts.set(name, (counts.get(name) ?? 0) + 1);
      return counts.get(name);
    };
    return handler(call, visit);
  };
}

const milestone = { number: 3, title: "M3", description: "三つ目", due_on: "2027-01-31T08:00:00Z", state: "open", updated_at: at };
export const issue = (number, extra = {}) => ({
  number, html_url: `https://github.com/o/r/issues/${number}`, title: `課題 ${number}`, body: `本文 ${number}`, state: "open",
  labels: [], assignees: [], milestone: null, updated_at: at, created_at: at, ...extra,
});
const labels = (...names) => names.map(name => ({ name }));
const people = (...names) => names.map(login => ({ login }));

// o/r の Issue。取りに来るたびに次の版を返す。
const first = [
  issue(1, { labels: labels("ui", "P1"), assignees: people("alice", "bob"), milestone }),
  issue(2, { body: null, labels: labels("wip", "bug") }),
  issue(3, { labels: labels("bug", "low"), assignees: people("bob") }),
  issue(4, { labels: labels("in-progress"), assignees: people("alice") }),
  issue(5, { state: "closed", labels: labels("Bug"), body: "" }),
  issue(6), issue(7, { labels: labels("x", "y") }), issue(8, { pull_request: { url: "x" } }),
];
const later = "2026-12-02T00:00:00Z";
const second = [
  issue(1, { title: "外で直した 1", labels: labels("ui", "P1"), assignees: people("alice", "bob"), milestone, updated_at: later }),
  issue(2, { body: "外の本文", labels: labels("wip", "bug"), updated_at: later }),
  issue(3, { labels: labels("bug", "low"), assignees: people("bob"), state: "closed", updated_at: later }),
  issue(4, { labels: labels("in-review"), assignees: people("alice", "carol"), updated_at: later }),
  issue(5, { labels: labels("Bug"), body: "", updated_at: later }),
  issue(6, { title: "外 6", body: "外 6", updated_at: later }), issue(7, { labels: labels("y", "x"), updated_at: later }),
  issue(9, { labels: labels("critical", "bug") }),
];
const third = second.map(item => item.number === 2 ? { ...item, body: "外の本文 改" } : item.number === 6 ? { ...item, title: "外 6 改" } : item);

export const github = () => perCaller((call, visit) => {
  const [path, query = ""] = call.path.split("?");
  if (path === "/repos/o/r/issues") return { json: [first, first, second, third][visit("issues") - 1] ?? third };
  if (path === "/repos/o/r/milestones") return { json: visit("milestones") > 2 ? [{ ...milestone, title: "M3 改", state: "closed" }] : [milestone, { ...milestone, number: 4, description: null, due_on: null }] };
  if (path.startsWith("/repos/o/r/issues/") && call.method === "PATCH") return path.endsWith("/7") ? { status: 422, json: { message: "invalid" } } : { json: {} };
  if (path === "/repos/o/many/issues") {
    const page = Number(new URLSearchParams(query).get("page"));
    return { json: Array.from({ length: page === 1 ? 100 : 30 }, (_, index) => issue((page - 1) * 100 + index + 1)) };
  }
  if (path === "/repos/o/many/milestones") return { json: [] };
  if (path === "/repos/o/moved/issues") return { status: 301, headers: { location: "/repos/o/new/issues?state=all&per_page=100&page=1" }, json: {} };
  if (path === "/repos/o/new/issues") return { json: [issue(1)] };
  if (path === "/repos/o/moved/milestones") return { json: [] };
  if (path === "/search/commits") {
    const q = new URLSearchParams(query).get("q");
    if (!q.startsWith("repo:o/r ")) return { status: 403, json: { message: "rate limited" } };
    const commit = (sha, message, author = { name: "Alice", date: at }) => ({ sha, commit: { message, author } });
    if (q.includes('"#2"')) return { json: { items: [commit("d".repeat(40), "docs #2")] } };
    if (q.includes('"#3"')) return { json: { items: [] } };
    return { json: { items: [commit("a".repeat(40), "fix: ログイン (#4)\n\n詳細 #4"), commit("b".repeat(40), "refs #41"), commit("c".repeat(40), "test #4", null)] } };
  }
  if (path === `/repos/o/r/commits/${"a".repeat(40)}`) return { json: { files: [{ filename: "src/z.ts" }, { filename: "src/auth.ts" }] } };
  if (path === `/repos/o/r/commits/${"c".repeat(40)}`) return { json: { files: [{ filename: "src/auth.ts" }, { filename: "tests/old.spec.ts" }] } };
  if (path === `/repos/o/r/commits/${"d".repeat(40)}`) return { json: {} };
  if (path === "/repos/o/r") return { json: { default_branch: "feat/main" } };
  if (path === "/repos/o/r/git/trees/feat%2Fmain") return { json: { truncated: false, tree: [
    { path: "src/auth.ts", type: "blob" }, { path: "tests/auth.test.ts", type: "blob" }, { path: "src/__tests__/auth.ts", type: "blob" },
    { path: "tests", type: "tree" }, { path: "tests/other.test.ts", type: "blob" }] } };
  return { status: 401, json: { message: "Bad credentials" } };
});

const text = value => [{ plain_text: value.slice(0, 1) }, { plain_text: value.slice(1) }];
const page = (id, properties) => ({ id, url: `https://www.notion.so/${id}`, properties, last_edited_time: at });
export const notion = () => perCaller(async call => {
  if (call.path === "/v1/databases/slow/query") {
    await new Promise(done => setTimeout(done, 400));
    return { json: { has_more: false, next_cursor: null, results: [] } };
  }
  if (call.path === "/v1/databases/db-1/query") {
    if (JSON.parse(call.body).start_cursor) return { json: { has_more: false, next_cursor: null, results: [
      page("page-2", { "タイトル": { type: "title", title: [] }, "ステータス": { type: "select", select: { name: "Review 中" } }, "期限": { type: "date", date: null } }),
      page("page-3", {}) ] } };
    return { json: { has_more: true, next_cursor: "next", results: [
      page("page-1", { Name: { type: "title", title: text("頁の題") }, Description: { type: "rich_text", rich_text: text("説明文") },
        Status: { type: "status", status: { name: "In Progress" } }, Priority: { type: "select", select: { name: "URGENT" } },
        "Due Date": { type: "date", date: { start: "2027-02-01" } }, Assignee: { type: "people", people: [{ name: "Alice" }, {}] },
        Tags: { type: "multi_select", multi_select: [{ name: "b" }, { name: "a" }] } })] } };
  }
  if (call.path === "/v1/pages/page-1" && call.method === "PATCH") return { json: {} };
  return { status: 404, json: { message: "not found" } };
});

export const model = () => perCaller(call => {
  const { fields } = JSON.parse(JSON.parse(call.body).messages[1].content);
  if (fields.includes("title")) return { json: { choices: [{ message: { content: JSON.stringify({ fields: { status: "done" } }) } }] } };
  return { json: { choices: [{ message: { content: JSON.stringify({ fields: { description: "両方の本文" }, reason: "両方残した" }) } }] } };
});
export const tables = [{ query: "pm_projects", volatile: ["source_config.token"] }, "pm_tasks", "pm_task_snapshots", "pm_milestones",
  "pm_task_validations", "pm_conflicts", { query: "pm_analytics_cache", volatile: ["expires_at"] },
  // 同じ題の通知が複数あるので、どの Issue のものかを添えて並びを決める。
  // 配送の状態は、同じ backend の配送 (task-notify) がその行に触ったかどうかで変わるので比べない。配送は team_notify で比べる。
  `SELECT n.id, n.task_id, n.team_id, n.event, n.channel, n.dedupe_key, n.payload, n.created_at, t.external_id
    FROM task_notifications n LEFT JOIN pm_tasks t ON t.id = n.task_id WHERE n.event LIKE 'pm.%'`];
