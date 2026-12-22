// 管理者のトークンで、管理・設定の経路を比べる。
import { createHmac } from "node:crypto";
const secret = "parity-fixture-secret-0123456789-0123456789";
const part = value => Buffer.from(JSON.stringify(value)).toString("base64url");
const token = (sub, role) => {
  const text = `${part({ alg: "HS256", typ: "JWT" })}.${part({ sub, role, name: "Fixture", email: "fixture@example.invalid", iat: 1767225600, exp: 4102444800 })}`;
  return `Bearer ${text}.${createHmac("sha256", secret).update(text).digest("base64url")}`;
};
const admin = { authorization: token("admin", "admin") }, general = { authorization: token("general", "general") };
const at = "2026-12-01 01:02:03.456789";
const caught = { fails: "Node の経路が自分で 500 にする" }, off = { fails: "切った・外したモジュールは 503" };
const as = (headers, steps) => steps.map(([method, path, body, more]) => ({ method, path, headers, ...(body === undefined ? {} : { body }), ...more }));
export default {
  env: { ACTIO_LOCAL_MODE: "0", JWT_SECRET: secret },
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('admin', '${at}', '${at}'), ('general', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO app_settings VALUES ('app.name', 'Fixture', '${at}');
    CREATE TABLE parity_types (n integer, big bigint, small smallint, real_value real, double_value double precision, exact numeric,
      yes boolean, words text, doc jsonb, plain json, day date, clock time, local timestamp, zoned timestamptz, id uuid);
    INSERT INTO parity_types VALUES (1, 9007199254740993, 2, 1.5, 0.1, 1.10, true, '日本語 "x"', '{"b":[1,{}],"a":null}', '[1, 2]',
      '2026-12-01', '01:02:03', '${at}', '${at}+09', '00000000-0000-4000-8000-000000000001'), (-1, NULL, NULL, 'NaN', 'Infinity', NULL, false, '', 'null', '"x"',
      NULL, NULL, NULL, NULL, NULL);
    CREATE TABLE parity_many AS SELECT generate_series(1, 1500) AS n;`,
  steps: [
    ...as({}, [["GET", "/api/settings"], ["GET", "/api/user-prefs"], ["GET", "/api/tasks/plugins"], ["GET", "/api/admin/modules"],
      ["GET", "/api/admin/modules/manifests"], ["GET", "/nope"], ["GET", "/api/example/hello"]]),
    ...as(general, [["GET", "/api/settings"], ["GET", "/api/admin/modules"], ["GET", "/api/user-prefs"], ["PUT", "/api/user-prefs", { preferences: { a: "1" } }]]),
    ...as(admin, [
      ["GET", "/api/settings"], ["GET", "/api/settings/nope"], ["PUT", "/api/settings", "{bad", caught], ["PUT", "/api/settings", "null", caught], ["PUT", "/api/settings", {}],
      ["PUT", "/api/settings", { settings: "x" }], ["PUT", "/api/settings", { settings: { "app.name": "N", extra: "1", skipped: 2 } }],
      ["PUT", "/api/settings", { settings: ["first"] }], ["GET", "/api/settings"],
      ["GET", "/api/secrets/status"], ["GET", "/api/secrets/keys"], ["GET", "/api/secrets/value/HOME"], ["POST", "/api/secrets/refresh"],
      ["PUT", "/api/secrets/X", {}], ["DELETE", "/api/secrets/X"],
      ["GET", "/api/admin/activity-logs?limit=5", undefined, { ignoreBody: true }],
      ["GET", "/api/admin/db/tables"], ["GET", "/api/admin/db/tables/parity_types"], ["GET", "/api/admin/db/tables/parity_many?limit=900&offset=1200"],
      ["GET", "/api/admin/db/tables/parity_many?limit=3x&offset=%202"], ["GET", "/api/admin/db/tables/parity_many?limit=&offset="],
      ["GET", "/api/admin/db/tables/parity_many?limit=0"], ["GET", "/api/admin/db/tables/module_installations"],
      ["GET", "/api/admin/db/tables/missing?limit=-1"], ["GET", "/api/admin/db/tables/a-b"], ["GET", "/api/admin/db/nope"],
      ["GET", "/api/admin/db/tables/parity_many?limit=-1", undefined, caught], ["GET", "/api/admin/db/tables/parity_many?limit=abc", undefined, caught],
      ["POST", "/api/admin/modules/install-package"], ["POST", "/api/admin/modules/install-package", { packageName: "no-such-package" }],
      // 読み込みに失敗した理由の文は実行環境ごとに違う (設計書 N3)。status だけを比べる。
      ["POST", "/api/admin/modules/install-package", { packageName: "no-such-package", packageVersion: "1" }, { ignoreBody: true, ...caught }],
      ["GET", "/api/admin/modules"], ["POST", "/api/admin/modules/none/enable", "{bad"], ["POST", "/api/admin/modules/example/enable", "{bad"],
      ["POST", "/api/admin/modules/example/enable", { scopeType: "team" }], ["POST", "/api/admin/modules/example/disable", { scopeType: "group", scopeId: "g" }],
      ["GET", "/api/example/hello"], ["POST", "/api/admin/modules/example/disable", {}], ["GET", "/api/example/hello", undefined, off], ["GET", "/api/example/nope", undefined, off],
      ["GET", "/api/admin/modules"], ["POST", "/api/admin/modules/example/enable", {}], ["GET", "/api/example/hello"],
      ["GET", "/api/settings/export", undefined, { compareHeaders: ["content-type", "content-disposition"] }],
      ["POST", "/api/admin/modules/example/uninstall"], ["GET", "/api/example/hello", undefined, off], ["GET", "/api/admin/modules"],
      ["POST", "/api/admin/modules/example/uninstall"]]),
  ],
  tables: ["app_settings", "module_installations", "module_states", "user_preferences"],
};
