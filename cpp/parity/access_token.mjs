// 認証: ローカルモードでない配備で、トークンの利用者・匿名としての応答。
// 移行済み経路 (GET /api/auth/me、/api/teams) はまだトークンの利用者を通さないので、匿名の応答だけを比べる (設計書 N2)。
import { createHmac, generateKeyPairSync, sign as signWith } from "node:crypto";

const secret = "parity-fixture-only";
const audience = "https://actio.example.test";
// 記録 (cpp/golden) をあとの日に流しても使えるように、期限を遠くに置く。
const issued = 1_798_000_000, expires = 4_000_000_000;
const part = value => Buffer.from(JSON.stringify(value)).toString("base64url");
const jwt = (claims, { alg = "HS256", key = secret } = {}) => {
  const data = `${part({ alg, typ: "JWT" })}.${part({ iat: issued, exp: expires, ...claims })}`;
  return `${data}.${createHmac(`sha${alg.slice(2)}`, key).update(data).digest("base64url")}`;
};
// v4.public: Cernere が Hub 経由の利用者に出す形。
const { privateKey, publicKey } = generateKeyPairSync("ed25519");
const size = value => { const out = Buffer.alloc(8); out.writeBigUInt64LE(BigInt(value)); return out; };
const paseto = claims => {
  const message = Buffer.from(JSON.stringify({ kind: "user_for_project", aud: audience, exp: "2099-01-01T00:00:00.000Z", ...claims }));
  const pieces = [Buffer.from("v4.public."), message, Buffer.alloc(0), Buffer.alloc(0)];
  const signed = Buffer.concat([size(pieces.length), ...pieces.flatMap(piece => [size(piece.length), piece])]);
  return `v4.public.${Buffer.concat([message, signWith(null, signed, privateKey)]).toString("base64url")}`;
};
const bearer = token => ({ authorization: `Bearer ${token}` });
const user = jwt({ sub: "user", role: "general" });
const admin = jwt({ sub: "root", role: "admin" });
const list = "/api/auth/users/list";
const at = "2026-12-01T00:00:0";

export default {
  env: { ACTIO_LOCAL_MODE: "0", JWT_SECRET: secret, ACTIO_PUBLIC_URL: `${audience}/`, CERNERE_FRONTEND_URL: "https://login.example.test/", ACTIO_BACKGROUND_JOBS: "1" },
  mocks: {
    CERNERE_URL: call => {
      if (call.path === "/.well-known/cernere-public-key")
        return { json: { keys: [{ kid: "k", public_key: publicKey.export({ format: "der", type: "spki" }).subarray(-32).toString("base64") }] } };
      if (call.path !== "/api/auth/exchange") return undefined;
      const { code } = JSON.parse(call.body);
      return code === "good" ? { json: { accessToken: "a", refreshToken: "r", user: { id: "fresh", displayName: "Fresh", email: "", role: "general" } } }
        : { status: 401, json: { error: "invalid code" } };
    },
  },
  seed: `
    INSERT INTO users(id, major, created_at, updated_at) VALUES ('user', NULL, '${at}0Z', '${at}0Z'), ('peer', 'design', '${at}1Z', '${at}1Z'),
      ('stranger', NULL, '${at}2Z', '${at}2Z'), ('lonely', NULL, '${at}3Z', '${at}3Z');
    INSERT INTO groups(id, name, created_by, created_at) VALUES ('group', 'Group', 'user', '${at}0Z'), ('other', 'Other', 'peer', '${at}0Z');
    INSERT INTO group_members(id, group_id, user_id, role, joined_at) VALUES ('m1', 'group', 'user', 'leader', '${at}0Z'),
      ('m2', 'group', 'peer', 'member', '${at}1Z'), ('m3', 'other', 'peer', 'leader', '${at}2Z'), ('m4', 'other', 'stranger', 'member', '${at}3Z');`,
  steps: [
    { path: "/api/auth/me" },
    { path: "/api/teams" },
    ...["GET", "POST"].map(method => ({ name: `存在しない経路 ${method}`, method, path: "/api/tasks/a/b/c", ...(method === "POST" && { body: {} }) })),
    { name: "存在しない経路 利用者", path: "/api/tasks/a/b/c", headers: bearer(user) },
    { name: "一覧 匿名", path: list },
    { name: "一覧 利用者", path: list, headers: bearer(user) },
    { name: "一覧 Cookie", path: list, headers: { cookie: `a=b; actio_token=${user}` } },
    { name: "一覧 グループなし", path: list, headers: bearer(jwt({ sub: "lonely" })) },
    { name: "一覧 userId のトークン", path: list, headers: bearer(jwt({ userId: "lonely" }, { alg: "HS512" })) },
    { name: "一覧 管理者", path: list, headers: bearer(admin) },
    { name: "一覧 PASETO", path: list, headers: bearer(paseto({ sub: "lonely" })) },
    { name: "一覧 PASETO の管理者", path: "/api/auth/users", headers: bearer(paseto({ sub: "root", role: "admin" })) },
    ...[["期限切れ", jwt({ sub: "user", exp: issued })], ["別の鍵", jwt({ sub: "user" }, { key: "other" })], ["利用者なし", jwt({})],
      ["期限が数でない", jwt({ sub: "user", exp: "soon" })], ["開始前", jwt({ sub: "user", nbf: expires - 1 })], ["壊れた値", "x"],
      ["PASETO の別の宛先", paseto({ sub: "lonely", aud: "https://other.example.test" })], ["PASETO の別の種類", paseto({ sub: "lonely", kind: "project" })],
      ["PASETO の期限切れ", paseto({ sub: "lonely", exp: "2026-01-01T00:00:00.000Z" })]]
      .map(([name, token]) => ({ name: `一覧 ${name}`, path: list, headers: bearer(token) })),
    { name: "全利用者 一般", path: "/api/auth/users", headers: bearer(user) },
    { name: "全利用者 管理者", path: "/api/auth/users", headers: bearer(admin) },
    { name: "役割の変更 一般", method: "PUT", path: "/api/auth/users/user/role", headers: bearer(user), body: { role: "admin" } },
    { name: "役割の変更 管理者", method: "PUT", path: "/api/auth/users/user/role", headers: bearer(admin), body: { role: "admin" } },
    { name: "プロフィール 匿名", path: "/api/profile/me" },
    { name: "プロフィール 利用者", path: "/api/profile/me", headers: bearer(user), fails: "Cernere の資格情報が無いので 502" },
    { name: "役割の設定", method: "PUT", path: "/api/profile/me/roles/group", headers: bearer(user), body: { roles: ["企画"] } },
    { name: "持ち主を名乗る", path: "/api/auth/ws-token", headers: bearer(jwt({ sub: "actio-local" })) },
    { path: "/api/auth/login-url" },
    { path: "/api/auth/login-url?origin=https%3A%2F%2Factio.example.test%2Fa%20b" },
    { name: "交換 コードなし", method: "POST", path: "/api/auth/exchange", body: {} },
    { name: "交換 壊れた JSON", method: "POST", path: "/api/auth/exchange", body: "{" },
    { name: "交換 拒否", method: "POST", path: "/api/auth/exchange", body: { authCode: "bad" } },
    { name: "交換", method: "POST", path: "/api/auth/exchange", body: { authCode: "good" } },
    { name: "ws-token なし", path: "/api/auth/ws-token" },
    { name: "ws-token", path: "/api/auth/ws-token", headers: { cookie: `actio_token=${user}` } },
    { ws: "connect", path: "/ws" },
    { ws: "connect", path: "/ws?token=x" },
    { ws: "connect", path: `/ws?token=${paseto({ sub: "lonely" })}` },
    { ws: "connect", path: `/ws?token=${jwt({ sub: "user", name: "N", role: "general" })}`, volatile: ["session_id"] },
    { ws: "connect", path: `/ws?token=${jwt({})}`, volatile: ["session_id"] },
    { ws: "group.create_event", payload: { groupId: "group", title: "W", date: "2027-01-06" } },
  ],
  tables: ["SELECT id, name, email, role FROM users ORDER BY id", "SELECT user_id, group_id, role_name FROM user_project_roles ORDER BY role_name"],
};
