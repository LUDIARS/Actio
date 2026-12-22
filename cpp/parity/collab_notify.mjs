// 通知管理。`/api/m5` と `/api/webhooks` は同じルーターの二重マウントなので、同じ step を両方に流す。
const at = "2026-12-01T00:00:00Z";
const steps = root => [
  { path: `${root}/notifications/preferences` },
  { name: "設定の作成", method: "PUT", path: `${root}/notifications/preferences`, body: { channel: `email${root}` } },
  { name: "設定の更新", method: "PUT", path: `${root}/notifications/preferences`, body: { channel: `email${root}`, enabledEvents: ["e"], reminder: { dayBefore: false, beforeMinutes: 0, morningOfTime: "" }, quietHoursEnd: "05:00" } },
  { name: "null は元の値を残す", method: "PUT", path: `${root}/notifications/preferences`, body: { channel: `email${root}`, enabledEvents: null, reminder: null, quietHoursStart: null } },
  { name: "channel なし", method: "PUT", path: `${root}/notifications/preferences`, body: {}, ignoreBody: true, fails: "Node は undefined を SQL の値に渡して必ず失敗する" },
  { name: "壊れた JSON", method: "PUT", path: `${root}/notifications/preferences`, body: "{" },
  { path: `${root}/notifications/preferences` },

  { path: `${root}/notifications/history` },
  { name: "他人の通知は消せない", method: "DELETE", path: `${root}/notifications/foreign` },
  { name: "無い通知", method: "DELETE", path: `${root}/notifications/missing` },
  { name: "通知の削除", method: "DELETE", path: `${root}/notifications/own${root.replaceAll("/", "-")}` },
  { path: `${root}/notifications/history` },

  { path: `${root}/templates` },
  { path: `${root}/templates/default` },
  { name: "無いテンプレート", path: `${root}/templates/missing` },
  { name: "テンプレート作成", method: "POST", path: `${root}/templates`, body: { event: `e${root}`, title: "{title}", body: "{day} {n}" }, save: { template: "template.id" } },
  { name: "テンプレート作成 (全項目)", method: "POST", path: `${root}/templates`, body: { event: `c${root}`, platform: "discord", title: "T {x}", body: "B {x}", useCodeBlock: true, codeBlockLang: "md" }, save: { code: "template.id" } },
  { name: "テンプレート更新", method: "PUT", path: `${root}/templates/{{template}}`, body: { title: "[{title}]", codeBlockLang: "js" } },
  { name: "null は言語だけ消す", method: "PUT", path: `${root}/templates/{{template}}`, body: { title: null, codeBlockLang: null } },
  { name: "無いテンプレートの更新は本文より先", method: "PUT", path: `${root}/templates/missing`, body: "{" },

  { name: "描画: DB のテンプレート", method: "POST", path: `${root}/templates/preview`, body: { event: `e${root}`, platform: "slack", sampleData: { title: "$& $$ $1", day: 6, n: null } } },
  { name: "描画: コードブロック", method: "POST", path: `${root}/templates/preview`, body: { event: `c${root}`, platform: "discord", sampleData: { x: 1.5 } } },
  { name: "描画: 組み込み", method: "POST", path: `${root}/templates/preview`, body: { event: "reservation.created" } },
  { name: "描画: 組み込み (値つき)", method: "POST", path: `${root}/templates/preview`, body: { event: "reservation.reminder", sampleData: { title: "{room}", day: "2", period: true, room: ["a", 1], minutes: { a: 1 } } } },
  { name: "描画: 範囲外の曜日", method: "POST", path: `${root}/templates/preview`, body: { event: "schedule.changed", sampleData: { day: 9, major: "", changeType: false } } },
  { name: "描画: 該当なし", method: "POST", path: `${root}/templates/preview`, body: { event: "x", sampleData: { 2: "b", 1: "a" } } },
  { name: "描画: すべての event 用", method: "POST", path: `${root}/templates/preview`, body: { event: "x", platform: "line", sampleData: { x: "y" } } },
  { name: "描画: event なし", method: "POST", path: `${root}/templates/preview`, body: {}, ignoreBody: true, fails: "Node は undefined を SQL の値に渡して必ず失敗する" },

  { name: "既定のテンプレートは消せない", method: "DELETE", path: `${root}/templates/default` },
  { name: "テンプレート削除", method: "DELETE", path: `${root}/templates/{{template}}` },
  { name: "二重の削除", method: "DELETE", path: `${root}/templates/{{template}}` },
  { name: "テスト配信は廃止", method: "POST", path: `${root}/test-send`, body: "{", fails: "廃止した経路で、Node は常に 501" },

  { path: `${root}/webhooks` },
  { name: "webhook 作成", method: "POST", path: `${root}/webhooks`, body: { url: `https://example.invalid${root}`, events: ["e"], platform: "slack" }, volatile: ["secret"], save: { hook: "id" } },
  { name: "webhook 作成の壊れた JSON", method: "POST", path: `${root}/webhooks`, body: "{" },
  { path: `${root}/webhooks` },
  { name: "webhook のテスト配信は廃止", method: "POST", path: `${root}/webhooks/{{hook}}/test`, fails: "廃止した経路で、Node は常に 501" },
];
export default {
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}'), ('other', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO notifications(id, user_id, event, channel, title, body, created_at) VALUES
      ('own-api-m5', 'actio-local', 'e', 'in_app', 'N1', 'b', '${at}'), ('own-api-webhooks', 'actio-local', 'e', 'in_app', 'N2', 'b', '${at}'),
      ('keep', 'actio-local', 'e', 'in_app', 'N3', 'b', '2026-12-02T00:00:00Z'), ('foreign', 'other', 'e', 'in_app', 'N4', 'b', '${at}');
    INSERT INTO notification_templates(id, event, platform, title, body, use_code_block, is_default, created_by, created_at, updated_at) VALUES
      ('default', '*', 'line', 'Any {x}', 'Body {x}', true, true, 'other', '${at}', '${at}');
    INSERT INTO webhook_endpoints(id, url, events, secret, created_by, created_at) VALUES
      ('w1', 'https://example.invalid/a', '["e"]', 'never-shown', 'actio-local', '${at}'),
      ('w2', 'https://example.invalid/b', '[]', 'never-shown', 'other', '${at}');`,
  steps: ["/api/m5", "/api/webhooks"].flatMap(steps),
  tables: ["notification_preferences", "notifications", "notification_templates",
    "SELECT id, url, events, length(secret) AS secret_length, is_active, created_by, fail_count, created_at FROM webhook_endpoints"],
};
