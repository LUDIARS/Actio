// PM の認証: ローカルモードでない配備で、匿名とトークンの利用者への応答。
// 移行済みの PM の経路はまだトークンの利用者を通さないので、匿名の応答だけを比べる (設計書 N2)。
import { createHmac } from "node:crypto";
import { github, notion, pmEnv, project, tables, users } from "../areas/pm/parity/mocks.mjs";

const secret = "parity-fixture-only";
const part = value => Buffer.from(JSON.stringify(value)).toString("base64url");
// 記録 (cpp/golden) をあとの日に流しても使えるように、期限を遠くに置く。
const jwt = claims => {
  const data = `${part({ alg: "HS256", typ: "JWT" })}.${part({ exp: 4_000_000_000, role: "general", ...claims })}`;
  return `${data}.${createHmac("sha256", secret).update(data).digest("base64url")}`;
};
const token = jwt({ sub: "other" });
const headers = { authorization: `Bearer ${token}` };
const p = "/api/pm/projects/theirs";
const migrated = [["GET", "/api/pm/projects"], ["POST", "/api/pm/projects"], ["GET", p], ["PUT", p], ["GET", `${p}/tasks`],
  ["GET", `${p}/conflicts`], ["POST", "/api/pm/conflicts/c/resolve"], ["GET", `${p}/reminders`], ["PUT", `${p}/reminders`],
  ["POST", `${p}/reminders/test`], ["GET", `${p}/analytics/critical-path`], ["GET", `${p}/analytics/decomposition`]];
const own = [["GET", `${p}/sync/status`], ["POST", `${p}/sync`], ["GET", `${p}/analytics/progress`], ["GET", `${p}/analytics/gompertz`],
  ["GET", `${p}/analytics/report`], ["PUT", "/api/pm/tasks/none"], ["GET", "/api/pm/tasks/none/related-commits"],
  ["GET", "/api/pm/tasks/none/test-coverage"], ["POST", "/api/pm/conflicts/none/auto-merge", "LLM の設定が無いので 503"], ["GET", "/api/pm/nothing/here"],
  ["PATCH", p], ["DELETE", p]];
const step = who => ([method, path, fails]) => ({ name: `${who} ${method} ${path}`, method, path, ...(who === "利用者" && { headers, fails }),
  ...(["POST", "PUT", "PATCH"].includes(method) && { body: {} }) });

export default {
  env: { ...pmEnv, ACTIO_LOCAL_MODE: "0", JWT_SECRET: secret, CERNERE_FRONTEND_URL: "https://login.example.test/" },
  mocks: { ACTIO_PM_GITHUB_API_URL: github(), ACTIO_PM_NOTION_API_URL: notion() },
  seed: users + project("theirs", "github", { owner: "o", repo: "r", token: "fixture-only" }, "other"),
  steps: [...[...migrated, ...own].map(step("匿名")), ...own.map(step("利用者")),
    { ws: "connect", path: `/ws?token=${token}`, volatile: ["session_id"] },
    // 作った人が所有者になる。行は tables で比べる。
    { ws: "pm.create_project", payload: { name: "W", source: "github", sourceConfig: { owner: "o", repo: "r", token: "fixture-only" } }, save: { w: "payload.id" }, volatile: ["payload.sourceConfig.token"] },
    { ws: "pm.sync", payload: { id: "{{w}}" } }],
  settleMs: 700,
  tables,
};
