// 外部 API の残り: クライアント管理 (ログイン)、文書、リマインダー・外部タスク (API キー)。
import { createRequire } from "node:module";
import { homedir } from "node:os";
import { join } from "node:path";

const work = process.env.ACTIO_CPP_WORK ?? join(homedir(), ".cache/actio-cpp");
const bcrypt = createRequire(join(work, "node-ref/package.json"))("bcryptjs");
const secret = "fixture-only-secret";
const hash = (bcrypt.default ?? bcrypt).hashSync(secret, 10);
const at = "2026-12-01T00:00:00Z";
const later = "2026-12-02T00:00:00Z";
const key = id => ({ "X-API-Client-ID": id, "X-API-Client-Secret": secret });
const clients = "/api/external/clients";
const reminders = "/api/external/reminders";
const tasks = "/api/external/tasks";
const R = key("scl_reminders");
const T = key("scl_tasks");
export default {
  // 外部クライアントによる状態の変化は Cc の変更列に残る。ほかの定期処理が Cc へ送る分は比べない。
  mocks: { CONCORDIA_URL: () => ({ status: 200, json: {} }) },
  calls: call => call.path === "/v1/management/events" ? { ...call, body: { ...call.body, event_key: call.body.event_key.replace(/\d+$/, "<時刻>") } } : null,
  settleMs: 500,
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}'), ('other', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO api_clients(id, user_id, client_id, client_secret_hash, name, scopes, is_active, created_at, updated_at) VALUES
      ('c1', 'actio-local', 'scl_reminders', '${hash}', 'R', '["reminders"]', true, '${at}', '${at}'),
      ('c2', 'other', 'scl_tasks', '${hash}', 'T', '["tasks"]', true, '${at}', '${at}'),
      ('c3', 'actio-local', 'scl_off', '${hash}', 'Off', '["tasks"]', false, '${later}', '${later}');
    INSERT INTO notifications(id, user_id, event, channel, title, body, created_at)
      VALUES ('n1', 'actio-local', 'e', 'in_app', 'N1', 'b', '${at}'), ('n2', 'other', 'e', 'in_app', 'N2', 'b', '${at}');
    INSERT INTO webhook_endpoints(id, url, events, secret, created_by, created_at) VALUES
      ('w1', 'https://example.invalid/a', '["e"]', 'never-shown', 'actio-local', '${at}'),
      ('w2', 'https://example.invalid/b', '[]', 'never-shown', 'other', '${at}');
    INSERT INTO tasks(id, owner_id, project_id, title, status, completed_at, created_at, updated_at) VALUES
      ('t1', 'other', 'p', 'T1', 'open', NULL, '${at}', '${at}'), ('t2', 'other', 'p', 'T2', 'done', '${at}', '${later}', '${at}'),
      ('t3', 'other', NULL, 'Private', 'open', NULL, '${at}', '${at}'), ('t4', 'other', 'q', 'T4', 'open', NULL, '${at}', '${at}');`,
  steps: [
    { path: "/api/external/docs" },

    { path: clients },
    { name: "作成 (scope の既定)", method: "POST", path: clients, body: { name: "New" }, volatile: ["client.clientId", "client.clientSecret"], save: { id: "client.id", key: "client.clientId", secret: "client.clientSecret" } },
    { name: "作成 (scope 指定)", method: "POST", path: clients, body: { name: "Scoped", scopes: ["tasks"] }, volatile: ["client.clientId", "client.clientSecret"], save: { scoped: "client.id" } },
    { name: "作成 (空の scope)", method: "POST", path: clients, body: { name: "None", scopes: [] }, volatile: ["client.clientId", "client.clientSecret"] },
    { name: "名前なし", method: "POST", path: clients, body: { scopes: ["x"] } },
    { name: "無い scope", method: "POST", path: clients, body: { name: "X", scopes: ["calendar", "x"] } },
    { name: "作成した鍵で読む", path: `${reminders}/notifications`, headers: { "X-API-Client-ID": "{{key}}", "X-API-Client-Secret": "{{secret}}" } },
    { name: "再発行", method: "POST", path: `${clients}/{{id}}/regenerate`, volatile: ["client.clientId", "client.clientSecret"], save: { key2: "client.clientId", secret2: "client.clientSecret" } },
    { name: "古い鍵", path: `${reminders}/notifications`, headers: { "X-API-Client-ID": "{{key}}", "X-API-Client-Secret": "{{secret}}" } },
    { name: "新しい鍵", path: `${reminders}/notifications`, headers: { "X-API-Client-ID": "{{key2}}", "X-API-Client-Secret": "{{secret2}}" } },
    { name: "他人のクライアントの再発行", method: "POST", path: `${clients}/c2/regenerate` },
    { name: "更新", method: "PUT", path: `${clients}/{{scoped}}`, body: { name: "Renamed", scopes: ["calendar", "scrum-master"], isActive: false }, volatile: ["client.clientId"] },
    { name: "空の更新", method: "PUT", path: `${clients}/{{scoped}}`, body: {}, volatile: ["client.clientId"] },
    { name: "無い scope への更新", method: "PUT", path: `${clients}/{{scoped}}`, body: { scopes: ["x"] } },
    { name: "他人のクライアントの更新は本文より先", method: "PUT", path: `${clients}/c2`, body: "{" },
    { name: "壊れた JSON の更新", method: "PUT", path: `${clients}/{{scoped}}`, body: "{" },
    { name: "削除", method: "DELETE", path: `${clients}/{{scoped}}` },
    { name: "二重の削除", method: "DELETE", path: `${clients}/{{scoped}}` },
    { name: "他人のクライアントの削除", method: "DELETE", path: `${clients}/c2` },

    { name: "鍵なし", path: `${tasks}?project=p` },
    { name: "未登録の鍵", path: `${tasks}?project=p`, headers: key("scl_none") },
    { name: "無効な鍵", path: `${tasks}?project=p`, headers: key("scl_off") },
    { name: "secret 違い", path: `${tasks}?project=p`, headers: { ...T, "X-API-Client-Secret": "x" } },
    { name: "scope 不足", path: `${tasks}?project=p`, headers: R },
    { name: "scope 不足は本文より先", method: "POST", path: tasks, headers: R, body: "{" },

    { name: "設定なし", path: `${reminders}/preferences`, headers: R },
    { name: "設定の作成", method: "PUT", path: `${reminders}/preferences`, headers: R, body: { channel: "email" } },
    { name: "設定の更新", method: "PUT", path: `${reminders}/preferences`, headers: R, body: { channel: "email", enabledEvents: ["e"], reminder: { dayBefore: false, beforeMinutes: 0, morningOfTime: "" }, quietHoursStart: "21:00" } },
    { name: "null は元の値を残す", method: "PUT", path: `${reminders}/preferences`, headers: R, body: { channel: "email", enabledEvents: null, reminder: null, quietHoursStart: null } },
    { name: "指定つきの作成", method: "PUT", path: `${reminders}/preferences`, headers: R, body: { channel: "push", enabledEvents: ["a", "b"], reminder: { dayBefore: false, dayBeforeTime: "17:00", before: false, beforeMinutes: 30 }, quietHoursEnd: "06:00" } },
    { name: "channel なし", method: "PUT", path: `${reminders}/preferences`, headers: R, body: {} },
    { path: `${reminders}/preferences`, headers: R },
    { path: `${reminders}/notifications`, headers: R },
    { path: `${reminders}/webhooks`, headers: R },

    { name: "一覧は新しい順", path: `${tasks}?project=p`, headers: T },
    { name: "project なしの一覧", path: tasks, headers: T },
    { name: "空の project", path: `${tasks}?project=`, headers: T },
    { name: "タスクの無い project", path: `${tasks}?project=none`, headers: T },
    { path: `${tasks}/t1`, headers: T },
    { name: "project の無いタスク", path: `${tasks}/t3`, headers: T },
    { name: "無いタスク", path: `${tasks}/none`, headers: T },
    { name: "タスク作成", method: "POST", path: tasks, headers: T, body: { projectId: "p", title: "A", ownerId: "other" } },
    { name: "タスク作成 (全項目)", method: "POST", path: tasks, headers: T, body: { project_id: "p", title: "B", ownerId: "other", description: "", priority: "high", deadline: "2027-01-08T09:00:00+09:00", estimatedMinutes: 45 } },
    { name: "日付だけの期限", method: "POST", path: tasks, headers: T, body: { projectId: "p", title: "C", ownerId: "other", deadline: "2027-01-08" } },
    { name: "期限: オフセットなし", method: "POST", path: tasks, headers: T, body: { projectId: "p", title: "D", ownerId: "other", deadline: "2027-01-08T09:00:00" } },
    { name: "期限: 空白区切り", method: "POST", path: tasks, headers: T, body: { projectId: "p", title: "D", ownerId: "other", deadline: "2027-01-08 9:00" } },
    { name: "期限: 斜線", method: "POST", path: tasks, headers: T, body: { projectId: "p", title: "D", ownerId: "other", deadline: "2027/1/8" } },
    { name: "期限: ミリ秒", method: "POST", path: tasks, headers: T, body: { projectId: "p", title: "D", ownerId: "other", deadline: "2027-01-08T09:00:00.123Z" } },
    { name: "期限: 数値はミリ秒", method: "POST", path: tasks, headers: T, body: { projectId: "p", title: "D", ownerId: "other", deadline: 1799366400123 } },
    { name: "期限: 1970年より前", method: "POST", path: tasks, headers: T, body: { projectId: "p", title: "D", ownerId: "other", deadline: -1 } },
    { name: "期限: 無い日付", method: "POST", path: tasks, headers: T, body: { projectId: "p", title: "D", ownerId: "other", deadline: "2027-13-01" } },
    { name: "期限: オブジェクト", method: "POST", path: tasks, headers: T, body: { projectId: "p", title: "D", ownerId: "other", deadline: { a: 1 } } },
    { name: "検査の順 1", method: "POST", path: tasks, headers: T, body: {} },
    { name: "検査の順 2", method: "POST", path: tasks, headers: T, body: { projectId: "p" } },
    { name: "検査の順 3", method: "POST", path: tasks, headers: T, body: { projectId: "p", title: "A", priority: "x" } },
    { name: "検査の順 4", method: "POST", path: tasks, headers: T, body: { projectId: "p", title: "A", ownerId: "other", priority: "x", deadline: "x" } },
    { name: "検査の順 5", method: "POST", path: tasks, headers: T, body: { projectId: "p", title: "A", ownerId: "other", deadline: "x" } },
    { name: "完了", method: "PUT", path: `${tasks}/t1`, headers: T, body: { status: "done" } },
    { name: "完了のまま", method: "PUT", path: `${tasks}/t2`, headers: T, body: { status: "done", priority: "critical" } },
    { name: "完了から戻す", method: "PUT", path: `${tasks}/t2`, headers: T, body: { status: "doing", estimatedMinutes: 10 } },
    { name: "見積りを消す", method: "PUT", path: `${tasks}/t2`, headers: T, body: { estimatedMinutes: null } },
    { name: "無い status", method: "PUT", path: `${tasks}/t2`, headers: T, body: { status: "x", priority: "x" } },
    { name: "無い priority", method: "PUT", path: `${tasks}/t2`, headers: T, body: { priority: "x" } },
    { name: "空の更新", method: "PUT", path: `${tasks}/t2`, headers: T, body: { title: "x" } },
    { name: "project の無いタスクの更新は本文より先", method: "PUT", path: `${tasks}/t3`, headers: T, body: "{" },
    { name: "壊れた JSON", method: "PUT", path: `${tasks}/t2`, headers: T, body: "{" },
  ],
  tables: [
    { query: "SELECT id, user_id, client_id, length(client_secret_hash) AS hash_length, left(client_secret_hash, 7) AS hash_head, name, scopes, is_active, last_used_at IS NOT NULL AS used, created_at, updated_at FROM api_clients", volatile: ["client_id"] },
    "notification_preferences", "tasks"],
};
