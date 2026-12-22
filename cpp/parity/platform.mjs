// 全経路に掛かる応答 (ヘッダー、CORS、存在しない経路) と、管理・設定の経路を持ち主として比べる。
const origin = "http://127.0.0.1:17881"; // run.mjs が渡す FRONTEND_URL
const edge = ["content-type", "cache-control", "vary", "access-control-allow-origin", "access-control-allow-credentials",
  "x-content-type-options", "x-frame-options", "x-xss-protection", "referrer-policy", "x-permitted-cross-domain-policies",
  "content-security-policy", "strict-transport-security"];
const preflight = ["cache-control", "vary", "access-control-allow-origin", "access-control-allow-credentials",
  "access-control-allow-methods", "access-control-allow-headers", "x-frame-options"];
export default {
  steps: [
    { name: "移行済み経路のヘッダー", path: "/api/health/live", compareHeaders: edge },
    { name: "許した origin", path: "/api/timetable", headers: { origin }, compareHeaders: edge },
    { name: "別の origin", path: "/api/timetable", headers: { origin: "http://127.0.0.1:1" }, compareHeaders: edge },
    { name: "公開イシュー", path: "/api/public/issues", compareHeaders: edge },
    { name: "HEAD", method: "HEAD", path: "/api/timetable", compareHeaders: edge },
    { name: "存在しない経路", path: "/nope", compareHeaders: edge },
    { name: "存在しない API", method: "POST", path: "/api/nope", body: {}, compareHeaders: edge },
    { name: "存在しない method", method: "DELETE", path: "/api/timetable", compareHeaders: edge },
    { name: "末尾のスラッシュ", path: "/api/timetable/", compareHeaders: edge },
    { name: "空の区切り", path: "/api//timetable", compareHeaders: edge },
    { name: "不正な % 列", path: "/api/timetable%zz", compareHeaders: edge },
    { name: "preflight", method: "OPTIONS", path: "/api/tasks", compareHeaders: preflight,
      headers: { origin, "access-control-request-method": "PUT", "access-control-request-headers": "content-type , x-a" } },
    { name: "存在しない経路の preflight", method: "OPTIONS", path: "/nope", headers: { origin: "http://127.0.0.1:1" }, compareHeaders: preflight },
    { name: "境界の外からの存在しない経路", path: "/nope", headers: { "x-forwarded-for": "192.0.2.1" } },
    { name: "境界の外からの preflight", method: "OPTIONS", path: "/api/tasks", headers: { origin: "https://example.invalid" } },
  ],
};
