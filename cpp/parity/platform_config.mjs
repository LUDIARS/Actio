// 起動時に読む設定の層: 注入された環境変数、Excubitor の runtime-config、secret-agent から受け取る secret。
// secret-agent への要求 (外部への要求) と、設定が効いた結果を比べる。
const stored = "http://127.0.0.1:5";
export default {
  env: {
    EXCUBITOR_AGENT_TOKEN: "parity-fixture-agent",
    EXCUBITOR_SERVICE_CONFIG_JSON: JSON.stringify({ CORS_ORIGIN: stored, NODE_ENV: "production", ACTIO_SECRET_KEYS: "FIXTURE_ONE, FIXTURE_TWO FIXTURE_ONE", ignored: "x" }),
  },
  mocks: { EXCUBITOR_URL: () => ({ status: 200, json: { source: "vault", secrets: { FIXTURE_ONE: "fixture-value" } } }) },
  steps: [
    { name: "保存された CORS_ORIGIN", path: "/api/timetable", headers: { origin: stored }, compareHeaders: ["access-control-allow-origin"] },
    { name: "注入された FRONTEND_URL は負ける", path: "/api/timetable", headers: { origin: "http://127.0.0.1:17881" }, compareHeaders: ["access-control-allow-origin"] },
    // NODE_ENV は注入された development が勝つ。
    { name: "注入された NODE_ENV", path: "/api/timetable", compareHeaders: ["strict-transport-security"] },
  ],
};
