// 独立した Discord アプリの Interactions Endpoint (署名の検証と応答)。discord.com には接続しない。
import { createPrivateKey, createPublicKey, sign } from "node:crypto";
import { at, guild, record, teamRow } from "./fixtures/chat_relay.mjs";

const seed = "42".repeat(32);
const privateKey = createPrivateKey({ key: Buffer.from(`302e020100300506032b657004220420${seed}`, "hex"), format: "der", type: "pkcs8" });
const publicKey = createPublicKey(privateKey).export({ format: "der", type: "spki" }).subarray(-32).toString("hex");
const interaction = (body, { age = 0, team = "team", tamper = "", headers = {} } = {}) => {
  const raw = typeof body === "string" ? body : JSON.stringify(body);
  const timestamp = String(Math.floor(Date.now() / 1000) - age);
  // 署名は 5 分しか通らないので、記録を流すときは signed から作り直す。
  const fill = ["x-signature-timestamp", "x-signature-ed25519"].filter(name => !(name in headers));
  return { method: "POST", path: `/api/chat/commands/discord/${team}/interactions`, body: raw + tamper, signed: { seed, age, raw, fill }, headers: {
    "x-signature-timestamp": timestamp, "x-signature-ed25519": sign(null, Buffer.from(timestamp + raw), privateKey).toString("hex"), ...headers } };
};
const command = data => ({ type: 2, guild_id: guild, channel_id: "200000", data });
const add = options => command({ name: "backlog", type: 1, options: [{ name: "add", type: 1, options }] });
const text = value => ({ name: "text", type: 3, value });
const link = value => ({ name: "message", type: 3, value });
const connection = { platform: "discord", workspaceId: guild, backlogChannelId: "200000", tokenRef: "ACTIO_DISCORD_MAIN", dailyAt: "09:00", timezone: "Asia/Tokyo",
  enabled: true, joinDiscussion: false, teamId: "team", revision: 1, enabledAt: at };

// このルーターは、分類できない失敗をすべて 503 にする。
const fails = "Node の onError が 503 にする";

export default {
  env: { ACTIO_CHAT_MODE: "discord", ACTIO_DISCORD_MAIN_PUBLIC_KEY: publicKey },
  // token の値を渡さないので、Node 版の定期処理もこの接続では discord.com へ出る前に止まる。
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}') ON CONFLICT DO NOTHING;
    ${["team", "stopped", "nokey"].map(teamRow).join("\n")}
    ${record("team", "connection", "discord", connection)}
    ${record("stopped", "connection", "discord", { ...connection, teamId: "stopped", backlogChannelId: "200002", enabled: false })}
    ${record("nokey", "connection", "discord", { ...connection, teamId: "nokey", backlogChannelId: "200003", enabled: false, tokenRef: "ACTIO_DISCORD_OTHER" })}`,
  steps: [
    { name: "PING", ...interaction({ type: 1 }) },
    { name: "改ざん", ...interaction({ type: 1 }, { tamper: " " }) },
    { name: "古い時刻", ...interaction({ type: 1 }, { age: 400 }) },
    { name: "未来の時刻", ...interaction({ type: 1 }, { age: -400 }) },
    { name: "数でない時刻", ...interaction({ type: 1 }, { headers: { "x-signature-timestamp": "1e9" } }) },
    { name: "短い署名", ...interaction({ type: 1 }, { headers: { "x-signature-ed25519": "ab" } }) },
    { name: "署名なし", method: "POST", path: "/api/chat/commands/discord/team/interactions", body: { type: 1 } },
    { name: "公開鍵の無いチーム", ...interaction({ type: 1 }, { team: "nokey" }) },
    { name: "無いチーム", ...interaction({ type: 1 }, { team: "none" }) },
    { name: "署名のある壊れた JSON", fails, ...interaction("{") },
    { name: "null", fails, ...interaction("null") },
    { name: "本文", ...interaction(add([text(" 検索を速く ")])) },
    { name: "リンク", ...interaction(add([link(`https://ptb.discord.com/channels/${guild}/200000/7001/`)])) },
    { name: "両方", ...interaction(add([text("a"), link(`https://discord.com/channels/${guild}/200000/7001`)])) },
    { name: "どちらもない", ...interaction(add([])) },
    { name: "別チャンネルのリンク", ...interaction(add([link(`https://discord.com/channels/${guild}/200009/7001`)])) },
    { name: "別サーバーのリンク", ...interaction(add([link("https://discord.com/channels/1/200000/7001")])) },
    { name: "長い本文", ...interaction(add([text("あ".repeat(3501))])) },
    { name: "上限の本文", ...interaction(add([text("あ".repeat(3500))])) },
    { name: "数の値", fails, ...interaction(add([text(5)])) },
    { name: "メッセージコマンド", ...interaction(command({ name: "バックログに追加", type: 3, target_id: "7001" })) },
    { name: "対象なし", ...interaction(command({ name: "バックログに追加", type: 3 })) },
    { name: "別のコマンド", ...interaction(command({ name: "other", type: 1 })) },
    { name: "別の種類", ...interaction({ type: 3 }) },
    { name: "別のチャンネル", ...interaction({ ...add([text("a")]), channel_id: "200009" }) },
    { name: "止まっている接続", ...interaction({ ...add([text("a")]), channel_id: "200002" }, { team: "stopped" }) },
    { name: "中継用の入場確認", method: "POST", path: "/api/chat/commands/access", body: { guildId: guild, channelId: "200000" } },
    { name: "Slack の接続", method: "PUT", path: "/api/teams/nokey/chat/connection", body: { revision: 0, connection: { platform: "slack", workspaceId: "T1", backlogChannelId: "C1", enabled: true } } },
    { name: "Bot の登録なし", method: "PUT", path: "/api/teams/nokey/chat/connection", body: { revision: 1, connection: { platform: "discord", workspaceId: guild, backlogChannelId: "200003", enabled: true } } },
    { name: "token の値がない", fails, method: "PUT", path: "/api/teams/nokey/chat/connection", body: { revision: 1, connection: { platform: "discord", workspaceId: guild, backlogChannelId: "200003", tokenRef: "ACTIO_DISCORD_OTHER", enabled: true } } },
    { name: "公開鍵の無いコマンド登録", method: "POST", path: "/api/teams/nokey/chat/commands", body: {} },
    { name: "token の無いコマンド登録", fails, method: "POST", path: "/api/teams/team/chat/commands", body: {} },
  ],
  tables: ["SELECT * FROM task_chat_records WHERE kind <> 'health'"],
};
