// チャット連携の経路 (設定・ログ・受付の確定・再送・入場確認)。定期処理は chat_cycle.mjs。
// Discord への要求は Concordia の代役が中継として受ける。
import { at, chatCalls, chatRelay, guild, intake, message, operation, record, teamRow } from "./fixtures/chat_relay.mjs";

const team = "/api/teams/team/chat";
const secret = "parity-chat-secret";
const connection = { platform: "discord", workspaceId: guild, backlogChannelId: "200000", tokenRef: "ACTIO_DISCORD_MAIN" };
const confirm = { revision: 2, title: " 題 ", purpose: "目的", change: "変更", acceptance: ["条件1", "条件2"], reviewNote: "確認した" };
// このルーターは、分類できない失敗をすべて 503 にする (routes.ts と command-routes.ts の onError)。
const fails = "Node の onError が 503 にする";
const connect = (body, extra = {}) => ({ method: "PUT", path: `${team}/connection`, body, ...extra });

export default {
  env: { ACTIO_CHAT_MODE: "concordia", ACTIO_CHAT_SHARED_SECRET: secret },
  mocks: { CONCORDIA_URL: chatRelay() },
  calls: chatCalls,
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}'), ('other', '${at}', '${at}') ON CONFLICT DO NOTHING;
    ${["team", "blocked", "second"].map(teamRow).join("\n")}
    INSERT INTO team_members(team_id, user_id, role) VALUES ('team', 'other', 'member'), ('second', 'actio-local', 'member');
    INSERT INTO project_refs(code, name, team_ids, synced_at) VALUES ('At', 'Actio', '["team"]', '${at}'), ('Xx', 'Other', '["second"]', '${at}');
    ${record("team", "channel", "200000", { id: "200000", parentId: null })}
    ${record("team", "channel", "9000", { id: "9000", parentId: "200000" }, { updated: "2026-12-01T00:00:01.000Z" })}
    ${message("team", "7001", "200000", "++バックログ追加 検索")}
    ${message("team", "7002", "200000", "100% の Search です")}
    ${message("team", "7003", "9000", "別のスレッド")}
    ${message("team", "7004", "200000", "", { deleted: true })}
    ${record("team", "cursor", "200000", { value: null, complete: true, at, deletionOffset: 5 })}
    ${intake("team", "aaaa", "7001")}
    ${intake("team", "bbbbb", "7004")}
    ${intake("team", "cccccc", "7001", { sourceDeleted: true })}
    ${intake("team", "ddddddd", "7001", { threadId: null })}
    ${operation("team", "op-unknown", "unknown")}
    ${operation("team", "op-failed", "failed")}
    ${operation("team", "op-sent", "sent")}
    ${operation("team", "op-di", "failed")}
    ${record("team", "discussion-delivery", "op-di", { channelId: "200000" })}
    ${record("team", "surface", "s1", { teamId: "team", sprintId: "s1", channelId: null, state: "pending", lastRevision: -1, lastError: null, logCaughtUp: false })}
    ${record("blocked", "health", "discord", { error: "確認してください", visibilityBlocked: true, at })}
    ${record("blocked", "intake", "zz", { id: "zz" })}
    ${record("blocked", "channel", "200000", { id: "200000" })}`,
  steps: [
    { path: `${team}/state` },
    { path: "/api/teams/blocked/chat/state" },
    { path: "/api/teams/missing/chat/state" },
    { path: `${team}/logs/200000` },
    { path: `${team}/logs/200000?q=${encodeURIComponent("検索")}` },
    { path: `${team}/logs/200000?q=Search&offset=1` },
    { path: `${team}/logs/200000?offset=` },
    { path: `${team}/logs/200000?offset=1e0&other=1` },
    { path: `${team}/logs/200000?offset=0x1` },
    { name: "負の offset", path: `${team}/logs/200000?offset=-1` },
    { name: "小数の offset", path: `${team}/logs/200000?offset=1.5` },
    { name: "数でない offset", path: `${team}/logs/200000?offset=a` },
    { name: "長い検索語", path: `${team}/logs/200000?q=${"x".repeat(201)}` },
    { path: `${team}/logs/404404` },
    { path: "/api/teams/blocked/chat/logs/200000" },

    { name: "ローカルチーム", method: "POST", path: "/api/teams/chat/local-team", body: { name: "　新チーム " }, save: { local: "id" } },
    { name: "作ったチームの状態", path: "/api/teams/{{local}}/chat/state" },
    { name: "作ったチームの設定", path: "/api/teams/{{local}}/settings" },
    { name: "作ったチームの計画", path: "/api/teams/{{local}}/planning" },
    { method: "POST", path: "/api/teams/chat/local-team", body: { name: "　" } },
    { method: "POST", path: "/api/teams/chat/local-team", body: { name: "a", extra: 1 } },
    { method: "POST", path: "/api/teams/chat/local-team", body: "{" },
    { method: "POST", path: "/api/teams/chat/local-team", body: "[]" },
    { name: "ローカルプロジェクト", method: "POST", path: "/api/teams/chat/local-project", body: { code: "New_1", name: "新", teamIds: ["{{local}}", "{{local}}"] } },
    { name: "同じコード", method: "POST", path: "/api/teams/chat/local-project", body: { code: "New_1", name: "新", teamIds: ["{{local}}"] } },
    { name: "リーダーでない", method: "POST", path: "/api/teams/chat/local-project", body: { code: "New_2", name: "新", teamIds: ["second"] } },
    { method: "POST", path: "/api/teams/chat/local-project", body: { code: "a b", name: "新", teamIds: ["second"] } },
    { method: "POST", path: "/api/teams/chat/local-project", body: { code: "a", name: "新", teamIds: [] } },
    { method: "POST", path: "/api/teams/chat/local-project", body: { code: "a", name: "新", teamIds: [1] } },
    { name: "作ったチームのプロジェクト", path: "/api/teams/{{local}}/projects" },

    connect({ revision: 0, connection }, { name: "接続の保存" }),
    connect({ revision: 0, connection }, { name: "古い版" }),
    connect({ revision: 1, connection: { ...connection, dailyAt: "08:30", timezone: "utc", joinDiscussion: true, categoryId: "300000" } }, { name: "接続の更新" }),
    connect({ revision: 2, connection: { ...connection, backlogChannelId: "200002" } }, { name: "接続先の変更は別の経路" }),
    connect({ revision: 0, connection: { platform: "slack", workspaceId: "T1", backlogChannelId: "C1" } }, { name: "二つ目の接続先" }),
    connect({ revision: 2, connection: { ...connection, enabled: true, backlogChannelId: "200001" } }, { name: "閲覧制限のあるチャンネル" }),
    connect({ revision: 2, connection: { ...connection, enabled: true, categoryId: "200000" } }, { name: "カテゴリでない" }),
    connect({ revision: 2, connection: { ...connection, enabled: true, backlogChannelId: "404404" } }, { name: "無いチャンネル", fails }),
    ...[{ tokenRef: "TOKEN" }, { workspaceId: "12" }, { workspaceId: "abcde" }, { dailyAt: "24:00" }, { timezone: "Asia/Nowhere" }, { timezone: "" },
      { platform: "teams" }, { enabled: "yes" }, { categoryId: null }, { unknown: 1 }].map(change =>
      connect({ revision: 2, connection: { ...connection, ...change } }, { name: `誤り ${JSON.stringify(change)}` })),
    ...["+09:00", "+0900", "-3", "JST", "GMT", "Etc/GMT+9", "asia/tokyo", "Etc/Unknown", "US/Pacific", "GMT+9"].map(timezone =>
      connect({ revision: 99, connection: { ...connection, timezone } }, { name: `タイムゾーン ${timezone}` })),
    connect({ revision: -1, connection }), connect({ revision: 1.5, connection }), connect("{"),
    { name: "別チームの同じチャンネル", method: "PUT", path: "/api/teams/second/chat/connection", body: { revision: 0, connection } },
    { name: "投稿先の変更 (未完了あり)", method: "PUT", path: `${team}/destination`, body: { revision: 2, connection: { ...connection, backlogChannelId: "200002" } } },
    { name: "投稿先の変更 (有効)", method: "PUT", path: `${team}/destination`, body: { revision: 2, connection: { ...connection, enabled: true } } },
    { name: "投稿先の変更 (接続なし)", method: "PUT", path: "/api/teams/second/chat/destination", body: { revision: 1, connection } },
    { name: "投稿先の変更 (版 0)", method: "PUT", path: `${team}/destination`, body: { revision: 0, connection } },
    { name: "別チームの接続", method: "PUT", path: "/api/teams/second/chat/connection", body: { revision: 0, connection: { ...connection, backlogChannelId: "200003" } } },
    { name: "投稿先の変更", method: "PUT", path: "/api/teams/second/chat/destination", body: { revision: 1, connection: { ...connection, backlogChannelId: "200002" } } },
    { name: "接続を有効にする", method: "PUT", path: "/api/teams/second/chat/connection", body: { revision: 2, connection: { ...connection, backlogChannelId: "200002", enabled: true } } },
    { name: "動いている接続の投稿先変更", method: "PUT", path: "/api/teams/second/chat/destination", body: { revision: 3, connection: { ...connection, backlogChannelId: "200003" } } },

    { name: "入場確認", method: "POST", path: "/api/chat/commands/access", headers: { authorization: `Bearer ${secret}` }, body: { guildId: "100000", channelId: "200002" } },
    { name: "止まっている接続", method: "POST", path: "/api/chat/commands/access", headers: { authorization: `Bearer ${secret}` }, body: { guildId: "100000", channelId: "200000" } },
    { method: "POST", path: "/api/chat/commands/access", headers: { authorization: `Bearer ${secret}` }, body: { guildId: "100000" } },
    { method: "POST", path: "/api/chat/commands/access", headers: { authorization: `Bearer ${secret}` }, body: { guildId: "1", channelId: "2", x: 1 } },
    { name: "入場確認の壊れた JSON", fails, method: "POST", path: "/api/chat/commands/access", headers: { authorization: `Bearer ${secret}` }, body: "{" },
    { name: "違う鍵", method: "POST", path: "/api/chat/commands/access", headers: { authorization: "Bearer parity-chat-secreT" }, body: { guildId: "1", channelId: "2" } },
    { name: "上限以下の本文", method: "POST", path: "/api/teams/chat/local-team", body: { name: "a".repeat(159_000) } },
    { name: "鍵なし", method: "POST", path: "/api/chat/commands/access", body: "{" },
    { name: "中継モードの interactions", method: "POST", path: "/api/chat/commands/discord/team/interactions", body: { type: 1 } },
    { name: "中継モードのコマンド登録", method: "POST", path: `${team}/commands`, body: {} },

    { name: "議論参加", method: "PUT", path: `${team}/discussion/200000`, body: { revision: 0, enabled: false } },
    { name: "議論参加 (Di 未設定)", fails, method: "PUT", path: `${team}/discussion/200000`, body: { revision: 1, enabled: true } },
    { name: "議論参加 (古い版)", method: "PUT", path: `${team}/discussion/200000`, body: { revision: 0, enabled: false } },
    { method: "PUT", path: `${team}/discussion/404404`, body: { revision: 0, enabled: false } },
    { method: "PUT", path: `${team}/discussion/200000`, body: { revision: 1 } },

    { name: "受付なし", method: "POST", path: `${team}/intakes/none/confirm`, body: confirm },
    { name: "古い版の確定", method: "POST", path: `${team}/intakes/aaaa/confirm`, body: { ...confirm, revision: 1 } },
    { name: "担当者がいない", method: "POST", path: `${team}/intakes/aaaa/confirm`, body: { ...confirm, assigneeId: "nobody" } },
    { name: "別チームのプロジェクト", method: "POST", path: `${team}/intakes/aaaa/confirm`, body: { ...confirm, projectId: "Xx" } },
    { name: "無いプロジェクト", method: "POST", path: `${team}/intakes/aaaa/confirm`, body: { ...confirm, projectId: "No" } },
    { name: "削除された元投稿", method: "POST", path: `${team}/intakes/cccccc/confirm`, body: confirm },
    ...[{ acceptance: [] }, { purpose: " " }, { deadline: "2027-01-01" }, { deadline: "2027-02-30T00:00:00Z" }, { deadline: "2027-01-01T09:00:00+09:00" },
      { deadline: "2027-01-01T24:00:00Z" }, { extra: 1 }, { projectId: "" }, { title: "x".repeat(201) }].map(change => (
      { name: `誤り ${JSON.stringify(change).slice(0, 40)}`, method: "POST", path: `${team}/intakes/aaaa/confirm`, body: { ...confirm, ...change } })),
    { name: "確定", method: "POST", path: `${team}/intakes/aaaa/confirm`, body: { ...confirm, assigneeId: "other", projectId: "At", deadline: "2027-01-01T09:30:00.5Z" } },
    { name: "二度目の確定", method: "POST", path: `${team}/intakes/aaaa/confirm`, body: confirm },
    { name: "スレッドの無い受付の確定", method: "POST", path: `${team}/intakes/ddddddd/confirm`, body: { ...confirm, deadline: "2027-01-02T09:30Z" } },

    { name: "再送 (不明)", method: "POST", path: `${team}/outbox/op-unknown/retry`, body: { expectedState: "unknown", checkedExternalState: true, reason: " 確認した " } },
    { name: "再送 (状態が違う)", method: "POST", path: `${team}/outbox/op-unknown/retry`, body: { expectedState: "unknown", checkedExternalState: true, reason: "r" } },
    { name: "議論の発言案", method: "POST", path: `${team}/outbox/op-di/retry`, body: { expectedState: "failed", checkedExternalState: true, reason: "r" } },
    { name: "外部を確かめていない", method: "POST", path: `${team}/outbox/op-failed/retry`, body: { expectedState: "failed", checkedExternalState: false, reason: "r" } },
    { method: "POST", path: `${team}/outbox/op-failed/retry`, body: { expectedState: "sent", checkedExternalState: true, reason: "r" } },
    { method: "POST", path: `${team}/outbox/none/retry`, body: { expectedState: "failed", checkedExternalState: true, reason: "r" } },
    { path: `${team}/state` },
    { path: "/api/tasks?team_id=team" },
  ],
  tables: ["task_chat_records", "task_chat_lease", "tasks", "team_refs", "team_members", "project_refs"],
};
