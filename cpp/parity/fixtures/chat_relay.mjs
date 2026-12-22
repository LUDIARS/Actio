// Concordia のチャット中継 (POST /v1/actio-chat/*) の代役。Discord と Slack の必要な部分だけを持つ。
// 投稿の ID は内容から作るので、送った内容が Node と C++ で違えば、保存される resultId も違ってくる。
import { createHash } from "node:crypto";

export const guild = "100000", bot = "50001";
const hash = value => BigInt(`0x${createHash("sha256").update(JSON.stringify(value)).digest("hex").slice(0, 14)}`);
const channel = (id, extra = {}) => ({ id, guild_id: guild, type: 0, parent_id: "300000", topic: null, permission_overwrites: [], ...extra });
const ok = json => ({ json });
const missing = message => ({ status: 404, json: { message } });

function discord(state, { path, method, body }) {
  const url = new URL(`https://discord.com${path}`), parts = url.pathname.split("/").slice(1);
  if (url.pathname === "/users/@me") return ok({ id: bot });
  if (parts[0] === "guilds" && parts[2] === "threads")
    return ok({ threads: state.channels.filter(entry => entry.type === 11 && !entry.archived) });
  if (parts[0] === "guilds" && method === "GET") return ok(state.channels);
  if (parts[0] === "guilds") {
    const created = channel(String(hash(body)), body);
    state.channels.push(created);
    return { status: 201, json: created };
  }
  const home = state.channels.find(entry => entry.id === parts[1]);
  if (!home) return missing("Unknown Channel");
  if (parts.length === 2) return ok(method === "PATCH" ? Object.assign(home, body) : home);
  if (parts[2] === "threads") {
    const old = state.channels.filter(entry => entry.archived && entry.parent_id === home.id);
    return ok({ threads: url.searchParams.get("before") ? old.slice(1) : old.slice(0, 1), has_more: !url.searchParams.get("before") && old.length > 1 });
  }
  const list = state.messages[home.id] ??= [];
  if (parts[4] === "threads") {
    const thread = channel(parts[3], { type: 11, parent_id: home.id, name: body.name });
    state.channels.push(thread);
    return { status: 201, json: thread };
  }
  if (parts[3]) {
    const found = list.find(entry => entry.id === parts[3]);
    return found ? ok(found) : missing("Unknown Message");
  }
  if (method === "POST") {
    const id = String(hash([home.id, body]));
    list.push({ id, channel_id: home.id, content: body.content, timestamp: "2026-12-02T00:00:00.000000+00:00", edited_timestamp: null,
      author: { id: bot, bot: true }, attachments: [] });
    return ok({ id });
  }
  const before = url.searchParams.get("before");
  return ok(list.filter(entry => !before || BigInt(entry.id) < BigInt(before)).sort((a, b) => BigInt(a.id) > BigInt(b.id) ? -1 : 1).slice(0, 100));
}

function slack(state, { path, body }) {
  const home = state.slack.find(entry => entry.id === body.channel);
  const page = list => ok({ ok: true, messages: list, has_more: false });
  const within = message => (!body.oldest || Number(message.ts) >= Number(body.oldest)) && (!body.latest || Number(message.ts) <= Number(body.latest));
  switch (path) {
    case "auth.test": return ok({ ok: true, user_id: "UBOT" });
    case "conversations.info": return ok(home ? { ok: true, channel: home } : { ok: false, error: "channel_not_found" });
    case "conversations.history": return page(home.messages.filter(within));
    case "conversations.replies": return page([...home.messages.filter(message => message.ts === body.ts), ...home.replies[body.ts] ?? []].filter(within));
    case "chat.postMessage": {
      const ts = `1764633600.${String(hash(body)).slice(0, 6)}`;
      (body.thread_ts ? home.replies[body.thread_ts] ??= [] : home.messages).push({ ts, text: body.text, user: "UBOT", bot_id: "B1" });
      return ok({ ok: true, ts });
    }
    case "conversations.list": return ok({ ok: true, channels: state.slack });
    case "conversations.create": {
      const created = { id: "CNEW", name: body.name, messages: [], replies: {} };
      state.slack.push(created);
      return ok({ ok: true, channel: created });
    }
    case "conversations.setTopic": home.topic = { value: body.topic }; return ok({ ok: true });
    case "conversations.archive": home.is_archived = true; return ok({ ok: true });
    default: return ok({ ok: false, error: "unknown_method" });
  }
}

/** channels は Discord のチャンネルとスレッド、messages は {チャンネル: [投稿]}。backend ごとに別の状態を持つ。 */
export function chatRelay({ channels = [], messages = {}, slack: slackChannels = [], review = () => ({ status: 503, json: {} }), fail = () => null } = {}) {
  const standard = [channel("200000"), channel("200002"), channel("200003"), channel("300000", { type: 4 }), channel("300001", { type: 4 }),
    channel("200001", { permission_overwrites: [{ id: guild, type: 0, allow: "0", deny: "1024" }] })];
  const states = new Map();
  return call => {
    const host = call.headers.host;
    if (!states.has(host)) states.set(host, structuredClone({ messages, slack: slackChannels, channels: [...standard, ...channels.map(entry => channel(entry.id, entry))] }));
    if (call.path === "/v1/actio-chat/review") return review(JSON.parse(call.body));
    if (call.path !== "/v1/actio-chat/request") return { status: 404, json: {} };
    const request = JSON.parse(call.body);
    return fail(request) ?? (request.platform === "slack" ? slack : discord)(states.get(host), request);
  };
}

/** 比べる送信を選ぶ。Node 版のほかの定期処理 (チーム同期・フェーズ) の分と、Slack の照合のうち実行中に作った投稿の
 *  時刻 (oldest) を文字列で含むものを除く。 */
export const chatCalls = call => {
  if (!call.path.startsWith("/v1/actio-chat/") && !call.path.startsWith("/internal/")) return null;
  return Number(call.body.body?.oldest) > Date.now() / 1000 - 3600 ? null : call;
};

// ── 初期データ ──────────────────────────────────────────────
export const at = "2026-12-01T00:00:00.000Z";
const quote = value => `'${JSON.stringify(value).replaceAll("'", "''")}'`;
export const record = (team, kind, id, body, { state = "saved", updated = at, revision = body.revision ?? 1 } = {}) =>
  `INSERT INTO task_chat_records(team_id,kind,id,state,revision,body,updated_at) VALUES ('${team}','${kind}','${id}','${state}',${revision},${quote(body)},'${updated}');`;
export const message = (team, id, channelId, content, extra = {}) => record(team, "message", id, { id, channelId, parentId: null, content,
  bot: false, deleted: false, occurredAt: `2026-12-01T00:00:${id.slice(-2)}.000Z`, editedAt: null, url: `https://discord.com/channels/${guild}/${channelId}/${id}`,
  attachments: [], teamId: team, actorId: null, ...extra });
export const intake = (team, id, messageId, extra = {}) => {
  const body = { id, teamId: team, channelId: "200000", messageId, threadId: "9000", revision: 2, content: "本文", sourceDeleted: false,
    state: "needs_review", review: null, reviewedRevision: 2, reviewError: null, taskId: null, confirmedBy: null, ...extra };
  return record(team, "intake", id, body, { state: body.state, updated: `2026-12-01T00:00:0${id.length % 10}.000Z` });
};
export const operation = (team, id, state, payload = { kind: "message", channelId: "200000", text: "t" }, createdAt = at) => record(team, "outbox", id,
  { id, teamId: team, payload, state, resultId: null, lastError: state === "sent" || state === "queued" ? null : "fetch failed", createdAt }, { state });
export const teamRow = id => `INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at) VALUES ('${id}', '${id}', '${id}', '{}', '{}', '${at}');`;
