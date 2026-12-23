// 担当 05: 期限前の検出と送信箱の配送。宛先はどちらも代役で、本物の Cc と Memoria には送らない。
const at = "2026-12-01T00:00:00Z";
// 両方の DB で同じ期限になるよう、読み込んだ時刻から決める。残りの分は四捨五入されるので 0.5 分ずらしておく。
const base = Date.now();
const later = minutes => new Date(base + minutes * 60_000).toISOString();
const row = (id, order, channel, team, payload, attempts = 0, status = "pending") =>
  `('${id}', NULL, ${team ? `'${team}'` : "NULL"}, 'seed', '${channel}', '${id}', '${JSON.stringify(payload)}', '${status}', ${attempts}, '前の誤り', '2026-12-01T00:00:${String(order).padStart(2, "0")}Z')`;
const answer = call => ({ status: call.body.includes("拒否") ? 500 : 201, json: {} });
export default {
  env: { ACTIO_BACKGROUND_JOBS: "1" },
  mocks: { CONCORDIA_URL: call => call.path.endsWith("/cards") ? answer(call) : { status: 404, json: {} }, MEMORIA_URL: answer },
  calls: (call, name) => name === "MEMORIA_URL" || call.path.endsWith("/cards") ? call : null,
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at) VALUES
      ('wide', 'wide', '広い', '{}', '{"notify_before_minutes": 600}', '${at}'), ('team', 'team', '既定', '{}', '{}', '${at}');
    INSERT INTO tasks(id, owner_id, assignee_id, team_id, title, status, deadline, created_at, updated_at) VALUES
      ('a-near', 'actio-local', NULL, NULL, '30 分後', 'open', '${later(30.5)}', '${at}', '${at}'),
      ('b-far', 'actio-local', NULL, NULL, '90 分後は既定の外', 'open', '${later(90.5)}', '${at}', '${at}'),
      ('c-wide', 'actio-local', 'other', 'wide', '設定を広げたチーム', 'in_progress', '${later(300.5)}', '${at}', '${at}'),
      ('d-default', 'actio-local', 'other', 'team', '既定のチームの外', 'open', '${later(300.5)}', '${at}', '${at}'),
      ('e-unknown', 'actio-local', NULL, 'unsynced', '未同期のチーム', 'blocked', '${later(20.5)}', '${at}', '${at}'),
      ('f-ai', 'actio-local', 'ai:dots', 'team', 'AI が責任者', 'open', '${later(40.5)}', '${at}', '${at}'),
      ('g-done', 'actio-local', NULL, NULL, '完了', 'done', '${later(30.5)}', '${at}', '${at}'),
      ('h-past', 'actio-local', NULL, NULL, '過ぎた', 'open', '${later(-30)}', '${at}', '${at}'),
      ('i-queued', 'actio-local', NULL, NULL, '積み済み', 'open', '${later(10.5)}', '${at}', '${at}');
    INSERT INTO task_notifications(id, task_id, team_id, event, channel, dedupe_key, payload, status, attempts, last_error, created_at) VALUES
      ('queued', 'i-queued', NULL, 'task.deadline_soon', 'memoria', 'task.deadline_soon:i-queued:${later(10.5)}', '{}', 'sent', 1, NULL, '${at}'),
      ${[row("n1", 1, "concordia", "te am/1", { kind: "task-kanban", title: "送れる", body: "b" }),
         row("n2", 2, "memoria", null, { title: "個人", body: "b", nested: { z: 1, a: [true, null] } }, 2),
         row("n3", 3, "concordia", "team", { title: "拒否" }),
         row("n4", 4, "memoria", null, { title: "拒否" }, 3),
         row("n5", 5, "memoria", null, { title: "拒否、最後の 1 回" }, 4),
         row("n6", 6, "concordia", null, { title: "チームなし" }),
         row("n7", 7, "pager", null, { title: "知らない経路" }),
         row("n8", 8, "memoria", null, { title: "送らない" }, 0, "skipped")].join(",\n      ")};`,
  steps: [{ path: "/api/health/live", ignoreBody: true }],
  tables: [{ query: "SELECT CASE WHEN event = 'seed' THEN id END AS id, task_id, team_id, event, channel, dedupe_key, payload, status, attempts, last_error, sent_at IS NOT NULL AS sent FROM task_notifications" }],
  settleMs: 1500,
};
