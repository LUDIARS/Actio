// 認証とプロフィール: ローカルモードの持ち主としての応答と、境界の拒否。
// Cernere とは WebSocket で話すので代役を立てられない。プロフィールは、資格情報が無いときの 502 を比べる。
const unconfigured = "CERNERE_URL と JWT_SECRET が無いので 503";
const unreachable = "Cernere の資格情報が無いので 502";
const at = "2026-12-01T00:00:0";
export default {
  seed: `
    INSERT INTO users(id, major, created_at, updated_at) VALUES ('peer', 'design', '${at}1Z', '${at}1Z'), ('stranger', NULL, '${at}2Z', '${at}2Z')
      ON CONFLICT DO NOTHING;
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}0Z', '${at}0Z')
      ON CONFLICT (id) DO UPDATE SET created_at = excluded.created_at, updated_at = excluded.updated_at;
    INSERT INTO groups(id, name, created_by, created_at) VALUES ('group', 'Group', 'actio-local', '${at}0Z'), ('other', 'Other', 'peer', '${at}0Z');
    INSERT INTO group_members(id, group_id, user_id, role, joined_at) VALUES ('m1', 'group', 'actio-local', 'leader', '${at}0Z'),
      ('m2', 'group', 'peer', 'member', '${at}1Z'), ('m3', 'other', 'peer', 'leader', '${at}2Z'), ('m4', 'other', 'stranger', 'member', '${at}3Z');
    INSERT INTO user_project_roles(id, user_id, group_id, role_name, created_at, updated_at)
      VALUES ('r1', 'peer', 'group', 'Designer', '${at}0Z', '${at}0Z'), ('r2', 'actio-local', 'group', 'Old', '${at}1Z', '${at}1Z');
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at) VALUES ('team', 'team', 'Team', '{}', '{}', '${at}0Z');`,
  steps: [
    { path: "/api/auth/me", compareHeaders: ["content-type", "cache-control"] },
    { path: "/api/auth/login-url?origin=http://localhost", compareHeaders: ["content-type", "cache-control"], fails: unconfigured },
    { name: "ログイン未設定での交換", method: "POST", path: "/api/auth/exchange", body: { authCode: "x" }, fails: unconfigured },
    { path: "/api/auth/ws-token" },
    { name: "ログアウト", method: "POST", path: "/api/auth/logout", headers: { cookie: "actio_token=x.y.z" }, compareHeaders: ["content-type", "set-cookie"] },
    { path: "/api/auth/users/list" },
    { path: "/api/auth/users" },
    { name: "役割の変更", method: "PUT", path: "/api/auth/users/peer/role", body: { role: "admin" } },
    { path: "/api/profile/me", fails: unreachable },
    { name: "プロフィール更新", method: "PUT", path: "/api/profile/me", body: { bio: "b" }, fails: unreachable },
    { name: "プロフィール更新の壊れた JSON", method: "PUT", path: "/api/profile/me", body: "{" },
    { path: "/api/profile/users/peer" },
    { path: "/api/profile/users/missing" },
    { path: "/api/profile/me/roles" },
    { path: "/api/profile/groups/group/roles" },
    { path: "/api/profile/groups/missing/roles" },
    { name: "役割の設定", method: "PUT", path: "/api/profile/me/roles/group", body: { roles: [" 企画 ", "", "進行"] } },
    { name: "役割の全消し", method: "PUT", path: "/api/profile/me/roles/group", body: {} },
    { name: "役割の再設定", method: "PUT", path: "/api/profile/me/roles/group", body: { roles: ["進行"] } },
    { name: "役割の壊れた JSON", method: "PUT", path: "/api/profile/me/roles/group", body: "{" },
    { name: "所属しないグループの役割", method: "PUT", path: "/api/profile/me/roles/other", body: "{" },
    { path: "/api/profile/me/roles" },
    ...[["x-forwarded-for", "127.0.0.1"], ["cf-ray", "1"], ["via", "1.1 proxy"], ["origin", "https://evil.example"], ["sec-fetch-site", "cross-site"]]
      .map(([name, value]) => ({ name: `境界の拒否 ${name}`, path: "/api/profile/me/roles", headers: { [name]: value }, compareHeaders: ["content-type", "cache-control"] })),
    { name: "持ち主を名乗らないトークンは無視", path: "/api/auth/ws-token", headers: { authorization: "Bearer x" } },
    { name: "AI メンバーの ID は本文より先に断る", method: "PUT", path: "/api/teams/team/members/ai:helper", body: "{" },
    { ws: "connect", volatile: ["session_id"] },
    { ws: "group.unknown" },
    { ws: "nothing.unknown" },
    { ws: "connect", path: "/ws?token=x", volatile: ["session_id"] },
  ],
  tables: ["SELECT id, name, email, major FROM users ORDER BY id", "SELECT user_id, group_id, role_name FROM user_project_roles ORDER BY role_name"],
};
