// 管理者のトークンで、Vault から受け取った secret の一覧と伏せた値を比べる。
import base from "./platform_admin.mjs";
const headers = base.steps.at(-1).headers;
export default {
  env: { ...base.env, EXCUBITOR_AGENT_TOKEN: "parity-fixture-agent", ACTIO_SECRET_KEYS: "FIXTURE_ONE FIXTURE_TWO FIXTURE_NONE" },
  mocks: { EXCUBITOR_URL: () => ({ status: 200, json: { source: "vault", secrets: { FIXTURE_ONE: "日本語の値です", FIXTURE_TWO: "" } } }) },
  steps: [["GET", "status"], ["GET", "keys"], ["GET", "value/FIXTURE_ONE"], ["GET", "value/FIXTURE_TWO"], ["GET", "value/FIXTURE_NONE"],
    ["GET", "value/TZ"], ["GET", "value/CERNERE_URL"], ["POST", "refresh"], ["GET", "keys"]].map(([method, path]) => ({ method, path: `/api/secrets/${path}`, headers })),
};
