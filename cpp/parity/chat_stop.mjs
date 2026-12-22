// 投稿の応答を待っている間に停止させる。打ち切られた 1 件だけが「結果不明」になり、残りは送信待ちのまま、実行権も残らない。
import { at, chatCalls, chatRelay, guild, operation, record, teamRow } from "./fixtures/chat_relay.mjs";

const silent = () => new Promise(done => setTimeout(done, 20_000, { status: 504, json: {} }).unref());
const say = text => ({ kind: "message", channelId: "200000", text });

export default {
  env: { ACTIO_BACKGROUND_JOBS: "1", ACTIO_CHAT_MODE: "concordia", ACTIO_CHAT_SHARED_SECRET: "parity-chat-secret" },
  mocks: { CONCORDIA_URL: chatRelay({ fail: ({ path, method }) => method === "POST" && path.endsWith("/messages") ? silent() : null }) },
  calls: chatCalls,
  seed: `
    ${teamRow("stop")}
    ${record("stop", "connection", "discord", { platform: "discord", workspaceId: guild, backlogChannelId: "200000", dailyAt: "23:59", timezone: "Etc/GMT+12",
      enabled: true, joinDiscussion: false, teamId: "stop", revision: 1, enabledAt: at })}
    ${["a", "b", "c"].map(id => operation("stop", id, "queued", say(id))).join("\n")}`,
  steps: [],
  settleMs: 3000,
  tables: ["SELECT id,state,body FROM task_chat_records WHERE kind='outbox' ORDER BY id", "task_chat_lease"],
};
