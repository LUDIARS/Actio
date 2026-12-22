// チャットの定期処理の 1 回分。チームごとに 1 つの場面を置き、起動時の 1 回で全部を進める。
import { at, bot, chatCalls, chatRelay, guild, intake, message, operation, record, teamRow } from "./fixtures/chat_relay.mjs";

const post = (id, content, extra = {}) => ({ id, channel_id: "200000", content, timestamp: `2026-12-01T00:00:${id.slice(-2)}.000000+00:00`, edited_timestamp: null,
  author: { id: "40001" }, attachments: [], ...extra });
const link = id => `https://discord.com/channels/${guild}/200000/${id}`;
const receipt = (id, description, extra = {}) => post(id, "", { author: { id: bot, bot: true }, webhook_id: bot, application_id: bot,
  interaction_metadata: { type: 2 }, embeds: [{ footer: { text: "other" } }, { description, footer: { text: "actio-backlog-command:v1" } }], ...extra });
const connect = (team, backlogChannelId, extra = {}) => {
  const platform = extra.platform ?? "discord";
  return record(team, "connection", platform, { platform, workspaceId: guild, backlogChannelId, dailyAt: "00:00", timezone: "Asia/Tokyo",
    enabled: true, joinDiscussion: false, teamId: team, revision: 1, enabledAt: "2026-12-01T00:00:05.000Z", ...extra });
};
const say = channelId => ({ kind: "message", channelId, text: "送る本文" });
const marked = (channel, operationId, index = 0, extra = {}) => post(`81${channel.slice(-2)}${index}1`, `前の投稿\n\n[actio:${operationId}:${index}]`,
  { channel_id: channel, author: { id: bot, bot: true }, ...extra });
const setting = (team, channelId, extra = {}) => record(team, "discussion-setting", channelId, { channelId, enabled: true, revision: 3, enabledAt: at, ...extra });
const talk = channel => [post("7101", "速くしたい", { channel_id: channel }), post("7102", "AI の意見", { channel_id: channel, author: { id: "60001", bot: true } }),
  post("7103", "どう思う？", { channel_id: channel }), post("7104", "/actio help", { channel_id: channel })];
const longText = `${"一".repeat(1000)}\n${"二".repeat(1000)}\n${"😀".repeat(1200)}`;
// 1 ページ (100 件) に収まらない履歴。古い順に ID が増える。
const long = (channel, count) => Array.from({ length: count }, (_, index) => post(String(1000 + index), `発言 ${index}`,
  { channel_id: channel, timestamp: new Date(Date.parse("2026-12-01T01:00:00Z") + index * 1000).toISOString().replace("Z", "000+00:00") }));
const teams = ["archive", "blocked", "denied", "deliver", "discuss", "drop", "intake", "later", "off", "paged", "resumed", "review", "slack", "spare"];

export default {
  env: { ACTIO_BACKGROUND_JOBS: "1", ACTIO_CHAT_MODE: "concordia", ACTIO_CHAT_SHARED_SECRET: "parity-chat-secret", DISCUTERE_EXTERNAL_DISCUSSION_SECRET: "parity-di-secret" },
  mocks: {
    CONCORDIA_URL: chatRelay({
      channels: [
        ...["210001", "210002", "210003", "210004", "210005", "210006", "210007", "210009", "210010"].map(id => ({ id })),
        { id: "210008", topic: "actio-sprint:archive:s1", permission_overwrites: [{ id: "77", type: 0, allow: "3072", deny: "0" }, { id: bot, type: 1, allow: "2048", deny: "0" }] },
        { id: "9001", type: 11, parent_id: "200000" }, { id: "9002", type: 11, parent_id: "200000", archived: true, thread_metadata: { archive_timestamp: "2026-11-02T00:00:00+00:00" } },
        { id: "9003", type: 11, parent_id: "200000", archived: true, thread_metadata: { archive_timestamp: "2026-11-01T00:00:00+00:00" } },
        { id: "9004", type: 12, parent_id: "200000" }, { id: "7301", type: 11, parent_id: "210001" }, { id: "9101", type: 11, parent_id: "210008" },
        { id: "9201", type: 11, parent_id: "210003" }, { id: "9202", type: 11, parent_id: "210003" }],
      messages: {
        200000: [post("7001", "有効にする前の投稿 ++バックログ追加"), post("7002", "++バックログ追加 有効にする前"), post("7006", "普通の会話 👍"),
          post("7007", "  ++バックログ追加：検索機能\n一覧の検索を速くする", { attachments: [{ filename: "図.png", url: "https://cdn.example/a.png", size: 1 }], edited_timestamp: "2026-12-01T00:00:30.000000+00:00" }),
          post("7008", "> ++バックログ追加 引用"), post("7009", `<@${bot}> バックログ追加: Bot へ`), post("7010", "<@99999> バックログ 別の Bot へ"), post("7011", "/backlog  add　全角空白"),
          post("7012", "++バックログ", { message_reference: { message_id: "7006", channel_id: "200000", guild_id: guild } }),
          post("7013", `++バックログ ${link("7006")}`), post("7014", `++バックログ ${link("7999")}`), post("7015", "++バックログ https://example.com/x"),
          post("7016", "++バックログ", { message_reference: { message_id: "7006", guild_id: "1" } }), receipt("7017", "スラッシュの本文"), receipt("7018", link("7001")),
          receipt("7019", "偽装", { author: { id: "99999", bot: true } }), post("7020", "++バックログ追加 Bot の投稿", { author: { id: "60001", bot: true } }), post("7021", "++バックログ"),
          post("7022", `++バックログ追加 ${"長い見出し👍".repeat(20)}`), post("7023", "++バックログ化したい")],
        9001: [post("7031", "既存スレッドの会話", { channel_id: "9001" })],
        210001: [post("7301", "++バックログ追加 スレッドがある", { channel_id: "210001" }), marked("210001", "reconciled", 0, {}), marked("210001", "impostor", 0, { author: { id: "40001" } })],
        210003: [post("7201", "++バックログ追加 元", { channel_id: "210003" })],
        9201: [post("7202", "目的は補足のとおり", { channel_id: "9201" })],
        210004: talk("210004"), 210005: talk("210005"), 210006: talk("210006"),
        210009: long("210009", 130), 210010: long("210010", 230),
        210002: [post("7401", "残っている", { channel_id: "210002" })],
      },
      slack: [{ id: "C1", name: "backlog", replies: { "1764633601.000100": [{ ts: "1764633602.000200", text: "補足", user: "U1" }] }, messages: [
          { ts: "1764633601.000100", text: "++バックログ追加 Slack から", user: "U1", reply_count: 1, files: [{ permalink: "https://files.example/1" }, { name: "x" }] },
          { ts: "1764633603.000300", text: "編集した", user: "U2", edited: { ts: "1764633604.5" } }, { ts: "1764633605.000100", subtype: "bot_message", text: "bot" }] },
        { id: "C2", name: "sprint", topic: { value: "actio-sprint:slack:s2" }, replies: {}, messages: [] }],
      review: ({ content }) => content.includes("失敗") ? { status: 500, json: {} } : content.includes("余分") ? { json: { title: "a", purpose: "", change: "", acceptance: [], questions: [], concerns: [], extra: 1 } }
        : { json: { title: " 見出し ", purpose: content.includes("目的") ? "目的" : "", change: "変更", acceptance: content.includes("目的") ? ["速い"] : [], questions: content.includes("目的") ? [] : ["いつまで？"], concerns: ["重複"] } },
      fail: ({ path, method, body, teamId }) => teamId === "denied" ? { status: 403, json: {} } : teamId === "drop" ? { status: 500, json: {} }
        : method === "POST" && body?.content?.startsWith("断られる") ? { status: 400, json: {} } : method === "POST" && body?.content?.startsWith("壊れる") ? { status: 502, json: {} }
        : path === "chat.postMessage" && body.text.startsWith("壊れる") ? { json: { ok: false, error: "rate_limited" } } : null,
    }),
    DISCUTERE_URL: call => {
      const { messages } = JSON.parse(call.body), last = messages.at(-1);
      const key = messages.length;
      return call.path !== "/internal/external-discussion/consider" ? null
        : { json: { status: "proposal", proposalId: String(key).padStart(64, "a"), text: "小さく試しましょう", stance: "pro", sourceMessageId: last.id } };
    },
  },
  calls: chatCalls,
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}') ON CONFLICT DO NOTHING;
    ${teams.map(teamRow).join("\n")}
    INSERT INTO tasks(id, owner_id, team_id, lane, title) VALUES ('t1', 'actio-local', 'review', 'backlog', '既存の題');
    ${connect("intake", "200000")}
    ${message("intake", "7006", "200000", "古い本文", { url: link("7006") })}

    ${connect("review", "210003", { timezone: "America/New_York", dailyAt: "23:59" })}
    ${message("review", "7201", "210003", "++バックログ追加 元")}
    ${intake("review", "with-goal", "7201", { channelId: "210003", threadId: "9201", state: "checking", content: "目的あり", reviewedRevision: null })}
    ${intake("review", "no-goal", "x1", { channelId: "210003", threadId: "9202", state: "checking", content: "不足", reviewedRevision: null })}
    ${intake("review", "fails", "x2", { channelId: "210003", threadId: "9202", state: "checking", content: "失敗", reviewedRevision: null })}
    ${intake("review", "strict", "x3", { channelId: "210003", threadId: "9202", state: "checking", content: "余分", reviewedRevision: null })}
    ${intake("review", "waiting", "x4", { channelId: "210003", threadId: null, state: "checking", content: "スレッド待ち", reviewedRevision: null })}

    ${connect("deliver", "210001")}
    ${operation("deliver", "long", "queued", { ...say("210001"), text: longText })}
    ${operation("deliver", "reconciled", "unknown", say("210001"))}
    ${operation("deliver", "impostor", "unknown", say("210001"))}
    ${operation("deliver", "interrupted", "sending", say("210001"))}
    ${operation("deliver", "refused", "queued", { ...say("210001"), text: "断られる" })}
    ${operation("deliver", "broken", "queued", { ...say("210001"), text: "壊れる" })}
    ${operation("deliver", "restricted", "queued", say("200001"))}
    ${operation("deliver", "gone", "queued", say("404404"))}
    ${operation("deliver", "thread-known", "unknown", { kind: "thread", channelId: "210001", messageId: "7301", intakeId: "i1", name: "n" })}
    ${operation("deliver", "thread-lost", "unknown", { kind: "thread", channelId: "210001", messageId: "7302", intakeId: "i1", name: "n" })}
    ${operation("deliver", "channel-new", "queued", { kind: "channel", sprintId: "s9", name: `sprint-${"長".repeat(100)}` })}
    ${operation("deliver", "channel-lost", "unknown", { kind: "channel", sprintId: "s8", name: "sprint-8" })}
    ${operation("deliver", "failed-before", "failed", say("210001"))}
    ${intake("deliver", "i1", "7301", { channelId: "210001", threadId: null })}
    ${record("deliver", "surface", "s9", { teamId: "deliver", sprintId: "s9", channelId: null, state: "archived", lastRevision: 0, lastError: null, logCaughtUp: false })}

    ${connect("archive", "210002", { archiveCategoryId: "300001" })}
    ${record("archive", "surface", "s1", { teamId: "archive", sprintId: "s1", channelId: "210008", state: "archived", lastRevision: 4, lastError: null, logCaughtUp: false })}
    ${operation("archive", "archive-1", "queued", { kind: "archive", sprintId: "s1", channelId: "210008" })}
    ${operation("archive", "archive-other", "queued", { kind: "archive", sprintId: "s2", channelId: "210002" })}
    ${operation("archive", "archive-unread", "queued", { kind: "archive", sprintId: "s3", channelId: "210007" })}
    ${message("archive", "7401", "210002", "残っている")}
    ${message("archive", "7402", "210002", "消えた", { attachments: [{ name: "a", url: "b" }] })}
    ${record("archive", "cursor", "210002", { value: JSON.stringify({ last: "7401", before: null, high: null }), complete: true, at, deletionOffset: 12 })}

    ${connect("discuss", "210004")}
    ${setting("discuss", "210004")}
    ${connect("later", "210005")}
    ${setting("later", "210005", { enabledAt: "2026-12-05T00:00:00.000Z" })}
    ${connect("spare", "210006")}
    ${setting("spare", "210006", { enabled: false })}
    ${operation("spare", "stale", "queued", say("210006"))}
    ${record("spare", "discussion-delivery", "stale", { channelId: "210006", sourceMessageId: "7101", sourceContent: "速くしたい", settingRevision: 3, platform: "discord" })}

    ${connect("paged", "210009")}
    ${setting("paged", "210009")}
    ${connect("resumed", "210010")}
    ${record("resumed", "cursor", "210010", { value: JSON.stringify({ last: "1020", before: "1110", high: "1200" }), complete: false, at, deletionOffset: 0 })}

    ${connect("denied", "210007")}
    ${connect("drop", "210007")}
    ${record("drop", "health", "discord", { error: "x", visibilityBlocked: true, at })}
    ${connect("blocked", "200001")}
    ${connect("off", "200002", { enabled: false })}

    ${connect("slack", "C1", { platform: "slack", workspaceId: "T1", enabledAt: "2025-01-01T00:00:00.000Z" })}
    ${operation("slack", "slack-post", "queued", say("C1"))}
    ${operation("slack", "slack-lost", "unknown", say("C1"))}
    ${operation("slack", "slack-broken", "queued", { ...say("C1"), text: "壊れる" })}
    ${operation("slack", "slack-channel", "queued", { kind: "channel", sprintId: "s5", name: "sprint-5" })}
    ${operation("slack", "slack-archive", "queued", { kind: "archive", sprintId: "s2", channelId: "C2" })}
    ${operation("slack", "slack-thread", "queued", { kind: "thread", channelId: "C1", messageId: "bad", intakeId: "none", name: "n" })}
    ${record("slack", "surface", "s2", { teamId: "slack", sprintId: "s2", channelId: "C2", state: "archived", lastRevision: 4, lastError: null, logCaughtUp: false })}`,
  steps: [],
  settleMs: 4000,
  tables: ["SELECT team_id, kind, id, state, revision, body::jsonb AS body FROM task_chat_records", "task_chat_lease"],
};
