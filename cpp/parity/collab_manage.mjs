// グループを管理する WebSocket コマンド、webhook の管理、通知の既読化。
import { createRequire } from "node:module";
import { homedir } from "node:os";
import { join } from "node:path";

const work = process.env.ACTIO_CPP_WORK ?? join(homedir(), ".cache/actio-cpp");
const bcrypt = createRequire(join(work, "node-ref/package.json"))("bcryptjs");
const secret = "fixture-only-secret";
const hash = (bcrypt.default ?? bcrypt).hashSync(secret, 10);
const at = "2026-12-01T00:00:00Z";
const invite = payload => ({ ws: "group.invite", payload });
const role = payload => ({ ws: "group.update_member_role", payload });
const modules = payload => ({ ws: "group.update_modules", payload });
const webhooks = root => [
  { name: "webhook 更新", method: "PUT", path: `${root}/webhooks/w1`, body: { url: `https://example.invalid${root}`, events: null, isActive: false, channelId: "c" } },
  { name: "空の更新", method: "PUT", path: `${root}/webhooks/w1`, body: {} },
  { name: "壊れた JSON は存在の確認より先", method: "PUT", path: `${root}/webhooks/missing`, body: "{" },
  { name: "無い webhook の更新", method: "PUT", path: `${root}/webhooks/missing`, body: {} },
  { name: "secret の再発行", method: "POST", path: `${root}/webhooks/w1/rotate-secret`, volatile: ["secret"] },
  { name: "無い webhook の再発行", method: "POST", path: `${root}/webhooks/missing/rotate-secret` },
  { path: `${root}/webhooks/w1/logs` },
  { name: "既読", method: "POST", path: `${root}/notifications/n1/read` },
  { name: "無い通知の既読", method: "POST", path: `${root}/notifications/missing/read` },
  { name: "webhook 削除", method: "DELETE", path: `${root}/webhooks/gone${root.replaceAll("/", "-")}` },
  { name: "無い webhook の削除", method: "DELETE", path: `${root}/webhooks/missing` },
];
export default {
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}'), ('other', '${at}', '${at}'), ('guest', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO groups(id, name, created_by, created_at) VALUES ('led', 'Led', 'other', '${at}'), ('joined', 'Joined', 'other', '${at}');
    INSERT INTO group_members(id, group_id, user_id, role, joined_at) VALUES
      ('m1', 'led', 'actio-local', 'leader', '${at}'), ('m2', 'led', 'other', 'owner', '${at}'),
      ('m3', 'joined', 'actio-local', 'member', '${at}'), ('m4', 'joined', 'other', 'owner', '${at}');
    INSERT INTO api_clients(id, user_id, client_id, client_secret_hash, name, scopes, is_active, created_at, updated_at)
      VALUES ('c1', 'actio-local', 'scl_reminders', '${hash}', 'R', '["reminders"]', true, '${at}', '${at}');
    INSERT INTO notifications(id, user_id, event, channel, title, body, created_at)
      VALUES ('n1', 'actio-local', 'e', 'in_app', 'N1', 'b', '${at}'), ('n2', 'actio-local', 'e', 'in_app', 'N2', 'b', '${at}');
    INSERT INTO webhook_endpoints(id, url, events, secret, created_by, created_at) VALUES
      ('w1', 'https://example.invalid/a', '["e"]', 'never-shown', 'actio-local', '${at}'),
      ('gone-api-m5', 'https://example.invalid/b', '[]', 'never-shown', 'actio-local', '${at}'),
      ('gone-api-webhooks', 'https://example.invalid/c', '[]', 'never-shown', 'actio-local', '${at}');
    INSERT INTO webhook_delivery_logs(id, webhook_id, delivery_id, event, status_code, success, created_at) VALUES
      ('l1', 'w1', 'd1', 'e', 200, true, '${at}'), ('l2', 'w1', 'd2', 'e', NULL, false, '2026-12-02T00:00:00Z');`,
  steps: [
    ...["/api/m5", "/api/webhooks"].flatMap(webhooks),
    { name: "外部 API の既読", method: "POST", path: "/api/external/reminders/notifications/n2/read", headers: { "X-API-Client-ID": "scl_reminders", "X-API-Client-Secret": secret } },
    { name: "外部 API の無い通知", method: "POST", path: "/api/external/reminders/notifications/missing/read", headers: { "X-API-Client-ID": "scl_reminders", "X-API-Client-Secret": secret } },
    { ws: "connect", volatile: ["session_id"] },
    invite({ groupId: "led", targetUserId: "guest" }),
    invite({ groupId: "led", targetUserId: "guest" }),
    invite({ groupId: "led" }),
    invite({ targetUserId: "guest" }),
    invite({ groupId: "missing", targetUserId: "guest" }),
    invite({ groupId: "joined", targetUserId: "guest" }),
    role({ groupId: "led", targetUserId: "guest", role: "leader" }),
    role({ groupId: "led", targetUserId: "guest", role: "x" }),
    role({ groupId: "led", targetUserId: "nobody", role: "member" }),
    role({ groupId: "led", targetUserId: "other", role: "member" }),
    role({ groupId: "joined", targetUserId: "other", role: "member" }),
    role({ groupId: "missing", targetUserId: "other", role: "member" }),
    role({ groupId: "led" }),
    { ...modules({ groupId: "led", enabledModules: ["pm"] }), volatile: ["message"] },
    modules({ groupId: "led", enabledModules: ["x"] }),
    modules({ groupId: "led", enabledModules: "pm" }),
    modules({ groupId: "joined", enabledModules: ["pm"] }),
    modules({}),
  ],
  tables: ["group_members", "notifications",
    "SELECT id, url, events, is_active, length(secret) AS secret_length FROM webhook_endpoints"],
};
