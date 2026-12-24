// Domain: external-modules
#include "discord_transport.hpp"
#include <algorithm>
#include <charconv>
#include <cstdint>
#include "discord_intake.hpp"
#include "portus/util.hpp"
#include "text.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:d7228d12 */
#include "contracts/split_contract.hpp" /* augur-inject:contract-predicate:7f96fbcc */

namespace actio::chat {
namespace {
using portus::Json;
constexpr std::uint64_t view_channel = 1024;
// Send messages, add reactions, and create or write in threads.
constexpr std::uint64_t write_channel = 2048 | 64 | (1ull << 35) | (1ull << 36) | (1ull << 38);

// Discord sends permission sets as decimal strings.
std::uint64_t permissions(const Json& value) {
    const auto text = value.is_number() ? value.dump() : value.as_string();
    std::uint64_t bits = 0;
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, bits);
    if (text.empty() || parsed.ec != std::errc{} || parsed.ptr != end) throw std::runtime_error("invalid Discord permissions");
    return bits;
}

bool hidden(const Json& channel) {
    return std::ranges::any_of(channel.at("permission_overwrites").items(), [](const Json& entry) {
        return (permissions(entry.at("deny")) & view_channel) != 0;
    });
}

// Snowflakes compared as integers of any length.
bool olderId(std::string_view a, std::string_view b) {
    if (!allDigits(a) || !allDigits(b)) throw std::runtime_error("invalid Discord ID");
    a.remove_prefix(std::min(a.find_first_not_of('0'), a.size()));
    b.remove_prefix(std::min(b.find_first_not_of('0'), b.size()));
    return a.size() != b.size() ? a.size() < b.size() : a < b;
}

bool notFound(const ChatError& error) { return std::string_view(error.what()).contains("HTTP 404"); }

bool firstAttempt(const Json& operation) { return operation.at("state") == "queued"; }

std::string sprintTopic(const Json& connection, const std::string& sprint) {
    return "actio-sprint:" + textAt(connection, "teamId") + ':' + sprint;
}
}

DiscordRest DiscordRest::direct(Remote remote, const std::string& token) {
    if (trimmed(token).empty()) throw ChatError("Discord Bot の資格情報が未設定です", 503);
    return DiscordRest([remote = std::move(remote), token](const std::string& path, const std::string& method, const Json& body) {
        RemoteRequest request;
        request.method = method;
        request.scheme = "Bot";
        request.bearer = token;
        if (!body.is_null()) request.body = body.dump();
        return send(remote, "https://discord.com/api/v10" + path, request);
    });
}

Json DiscordRest::call(const std::string& path, const std::string& method, const Json& body) const {
    const auto response = request_(path, method, body);
    if (!response.ok()) throw ChatError("Discord API HTTP " + std::to_string(response.status),
                                        response.status == 403 || response.status == 400 ? 400 : 503);
    return response.status == 204 ? Json() : parseJson(response.body);
}

std::vector<std::string> splitChatText(std::string_view text, std::size_t limit) { return ::augur::invoke_observed(::augur::ContractSpec{"C-265", "7e6b9fd8", "areas/chat/discord_transport.cpp:69"}, actio::chat::contracts::chat_pieces, [&]() -> std::vector<std::string> { /* augur-inject:contract-wrap:7e6b9fd8 */
    std::vector<std::string> parts;
    const auto units = toUtf16(text);
    std::u16string_view remaining = units;
    while (remaining.size() > limit) {
        auto split = remaining.rfind(u'\n', limit);
        if (split == std::u16string_view::npos || split * 2 < limit) split = limit;
        if (remaining[split - 1] >= 0xd800 && remaining[split - 1] < 0xdc00) --split;
        parts.push_back(toUtf8(remaining.substr(0, split)));
        remaining.remove_prefix(split);
    }
    if (!remaining.empty() || parts.empty()) parts.push_back(toUtf8(remaining));
    return parts;
}, text, limit); /* augur-inject:contract-end:7e6b9fd8 */ }

Json DiscordTransport::channel(const Json& connection, const std::string& id) {
    auto channel = rest_.call("/channels/" + portus::percent_encode_component(id));
    if (channel.at("guild_id") != connection.at("workspaceId")) throw ChatError("チャンネルのサーバーが一致しません", 400);
    if (channel.at("type") != Json(0) && channel.at("type") != Json(11))
        throw ChatError("通常のテキストチャンネルと公開スレッドのみ対応します", 400);
    if (hidden(channel)) throw ChatError("閲覧制限のあるチャンネルは対応していません", 400);
    return channel;
}

void DiscordTransport::identify() { me_ = textAt(rest_.call("/users/@me"), "id"); }

void DiscordTransport::validate(const Json& connection) {
    // channel() also refuses a restricted channel: its log must not reach the whole team.
    if (channel(connection, textAt(connection, "backlogChannelId")).at("type") != Json(0))
        throw ChatError("受付には通常のテキストチャンネルを指定してください", 400);
    for (const char* key : {"categoryId", "archiveCategoryId"}) {
        const auto& id = textAt(connection, key);
        if (id.empty()) continue;
        const auto category = rest_.call("/channels/" + id);
        if (category.at("type") != Json(4) || category.at("guild_id") != connection.at("workspaceId"))
            throw ChatError("保管先/作成先カテゴリが不正です", 400);
    }
    identify();
}

std::vector<std::string> DiscordTransport::threads(const Json& connection, const std::string& id) {
    channel(connection, id);
    std::vector<std::string> ids;
    const auto add = [&](const std::string& thread) {
        if (std::ranges::find(ids, thread) == ids.end()) ids.push_back(thread);
    };
    const auto active = rest_.call("/guilds/" + textAt(connection, "workspaceId") + "/threads/active");
    for (const auto& thread : active.at("threads").items()) {
        if (thread.at("parent_id") == Json(id) && thread.at("type") == Json(11)) add(textAt(thread, "id"));
    }
    std::string before;
    for (int page = 0; page < 100; ++page) {
        const auto result = rest_.call("/channels/" + id + "/threads/archived/public?limit=100"
            + (before.empty() ? "" : "&before=" + portus::percent_encode_component(before)));
        const auto& found = result.at("threads").items();
        for (const auto& thread : found) add(textAt(thread, "id"));
        if (!truthy(result.at("has_more"))) return ids;
        const auto next = found.empty() ? std::string() : textAt(found.back().at("thread_metadata"), "archive_timestamp");
        if (next.empty() || next == before) break;
        before = next;
    }
    throw ChatError("スレッド履歴の取得上限に達しました。保管は未完了です", 503);
}

std::vector<std::string> DiscordTransport::deleted(const Json& connection, const std::string& id,
                                                   const std::vector<std::string>& ids) {
    channel(connection, id);
    std::vector<std::string> removed;
    for (const auto& message : ids) {
        try {
            rest_.call("/channels/" + id + "/messages/" + message);
        } catch (const ChatError& error) {
            if (!notFound(error)) throw;
            removed.push_back(message);
        }
    }
    return removed;
}

// Backfill resumes across pages; the live high-water mark advances only after reaching the previous mark.
MessagePage DiscordTransport::messages(const Json& connection, const std::string& id, const Json& cursor) {
    const auto home = channel(connection, id);
    auto state = Json::object({{"last", nullptr}, {"before", nullptr}, {"high", nullptr}});
    if (truthy(cursor)) {
        const auto stored = parseJson(cursor.as_string());
        for (const char* key : {"last", "before", "high"}) {
            const auto* value = stored.find(key);
            if (!value || (!value->is_null() && !value->is_string())) throw std::runtime_error("invalid Discord cursor");
            state.set(key, *value);
        }
    }
    const auto page = rest_.call("/channels/" + id + "/messages?limit=100"
        + (truthy(state.at("before")) ? "&before=" + textAt(state, "before") : ""));
    if (!page.is_array()) throw std::runtime_error("invalid Discord history");
    auto sorted = page.items();
    std::ranges::stable_sort(sorted, [](const Json& a, const Json& b) { return olderId(textAt(a, "id"), textAt(b, "id")); });
    const auto newest = sorted.empty() ? Json() : sorted.back().at("id");
    const auto& last = state.at("last");
    const auto high = !state.at("high").is_null() ? state.at("high") : !newest.is_null() ? newest : last;
    const bool complete = sorted.size() < 100 || (truthy(last) && std::ranges::any_of(sorted, [&](const Json& message) {
        return !olderId(last.as_string(), textAt(message, "id"));
    }));
    const auto next = complete ? Json::object({{"last", high}, {"before", nullptr}, {"high", nullptr}})
                               : with(state, {{"high", high}, {"before", sorted.front().at("id")}});
    MessagePage result;
    result.complete = complete;
    result.cursor = next.dump();
    // Overlapping recent messages stay in, so that edits are seen.
    const auto parent = home.at("type") == Json(11) ? home.at("parent_id") : Json();
    for (const auto& message : sorted)
        result.messages.push_back(discordIncoming(message, textAt(connection, "workspaceId"), id, parent, me_));
    return result;
}

Json DiscordTransport::sourceMessage(const Json& connection, const std::string& id, const std::string& message) {
    // The source must be visible on the same intake channel; never copy from a private or unrelated one.
    if (id != textAt(connection, "backlogChannelId")) throw ChatError("同じ受付チャンネルの投稿を指定してください", 400);
    channel(connection, id);
    const auto raw = rest_.call("/channels/" + id + "/messages/" + message);
    if (raw.at("channel_id") != Json(id)) throw ChatError("元投稿のチャンネルが一致しません", 400);
    return without(discordIncoming(raw, textAt(connection, "workspaceId"), id, {}, ""), "intakeRequest");
}

std::optional<std::string> DiscordTransport::findMessage(const std::string& id, const std::string& marker,
                                                         const std::string& createdAt) {
    std::string before;
    for (int page = 0; page < 30; ++page) {
        const auto result = rest_.call("/channels/" + id + "/messages?limit=100" + (before.empty() ? "" : "&before=" + before));
        const auto& messages = result.items();
        for (const auto& message : messages) {
            if (textAt(message.at("author"), "id") == me_ && !truthy(message.at("webhook_id"))
                && textAt(message, "content").ends_with(marker)) return textAt(message, "id");
        }
        if (messages.size() < 100 || std::ranges::any_of(messages, [&](const Json& message) {
                return textAt(message, "timestamp") < createdAt;
            })) return std::nullopt;
        before = textAt(messages.back(), "id");
    }
    throw ChatError("配送履歴の照合が終わっていません。再送せず確認を待っています", 503);
}

std::string DiscordTransport::createChannel(const Json& connection, const Json& operation) {
    const auto& payload = operation.at("payload");
    const auto marker = sprintTopic(connection, textAt(payload, "sprintId"));
    const auto path = "/guilds/" + textAt(connection, "workspaceId") + "/channels";
    const auto channels = rest_.call(path);
    std::vector<std::string> matches;
    for (const auto& entry : channels.items()) {
        if (textAt(entry, "topic") == marker && entry.at("type") == Json(0)) matches.push_back(textAt(entry, "id"));
    }
    if (matches.size() > 1) throw ChatError("同じスプリントのチャンネルが複数あります", 503);
    if (!matches.empty()) return matches.front();
    if (!firstAttempt(operation)) throw ChatError("チャンネル作成の結果が不明です。外部状態を確認してください", 503);
    return textAt(rest_.call(path, "POST", Json::object({{"name", firstUnits(textAt(payload, "name"), 90)}, {"type", 0},
        {"topic", marker}, {"parent_id", connection.at("categoryId")}})), "id");
}

std::string DiscordTransport::createThread(const Json& operation) {
    const auto& payload = operation.at("payload");
    const auto& parent = textAt(payload, "channelId");
    const auto& message = textAt(payload, "messageId");
    // A thread created from a message has that message's ID, so a lost answer can be reconciled.
    try {
        const auto existing = rest_.call("/channels/" + message);
        if (existing.at("type") == Json(11) && existing.at("parent_id") == Json(parent)) return textAt(existing, "id");
    } catch (const ChatError& error) {
        if (!notFound(error)) throw;
    }
    if (!firstAttempt(operation)) throw ChatError("スレッド作成結果が不明です。照合を待っています", 503);
    return textAt(rest_.call("/channels/" + parent + "/messages/" + message + "/threads", "POST",
        Json::object({{"name", payload.at("name")}, {"auto_archive_duration", 10080}})), "id");
}

std::string DiscordTransport::archive(const Json& connection, const Json& home, const std::string& sprint) {
    if (!truthy(connection.at("archiveCategoryId"))) throw ChatError("保管カテゴリを設定してください", 400);
    if (textAt(home, "topic") != sprintTopic(connection, sprint))
        throw ChatError("Actioが管理するスプリントチャンネルではありません", 400);
    const auto& id = textAt(home, "id");
    for (const auto& thread : threads(connection, id))
        rest_.call("/channels/" + thread, "PATCH", Json::object({{"locked", true}, {"archived", true}}));
    auto overwrites = home.at("permission_overwrites").items();
    const auto& everyone = connection.at("workspaceId");
    if (std::ranges::none_of(overwrites, [&](const Json& entry) { return entry.at("id") == everyone; }))
        overwrites.push_back(Json::object({{"id", everyone}, {"type", 0}, {"allow", "0"}, {"deny", "0"}}));
    for (auto& entry : overwrites) {
        if (textAt(entry, "id") == me_) continue;
        const auto allow = permissions(entry.at("allow")) & ~write_channel, deny = permissions(entry.at("deny")) | write_channel;
        entry = with(entry, {{"allow", std::to_string(allow)}, {"deny", std::to_string(deny)}});
    }
    rest_.call("/channels/" + id, "PATCH", Json::object({{"parent_id", connection.at("archiveCategoryId")},
                                                         {"permission_overwrites", Json(overwrites)}}));
    return id;
}

std::string DiscordTransport::post(const Json& operation) {
    const auto& payload = operation.at("payload");
    const auto& id = textAt(payload, "channelId");
    std::string first;
    const auto pieces = splitChatText(textAt(payload, "text"));
    for (std::size_t index = 0; index < pieces.size(); ++index) {
        const auto marker = "[actio:" + textAt(operation, "id") + ':' + std::to_string(index) + ']';
        auto sent = findMessage(id, marker, textAt(operation, "createdAt"));
        if (!sent) {
            if (!firstAttempt(operation)) throw ChatError("投稿結果が不明です。配送記録を確認してください", 503);
            sent = textAt(rest_.call("/channels/" + id + "/messages", "POST", Json::object({
                {"content", pieces[index] + "\n\n" + marker},
                {"allowed_mentions", Json::object({{"parse", Json::array()}})}})), "id");
        }
        if (first.empty()) first = *sent;
    }
    if (first.empty()) throw ChatError("投稿IDを取得できません", 503);
    return first;
}

std::string DiscordTransport::deliver(const Json& connection, const Json& operation) {
    const auto& payload = operation.at("payload");
    const auto& kind = textAt(payload, "kind");
    if (me_.empty()) identify();
    if (kind == "channel") return createChannel(connection, operation);
    const auto home = channel(connection, textAt(payload, "channelId"));
    if (kind == "thread") return createThread(operation);
    if (kind == "archive") return archive(connection, home, textAt(payload, "sprintId"));
    return post(operation);
}
}
