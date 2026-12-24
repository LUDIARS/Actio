// Domain: external-modules
#include "discussion.hpp"
#include <algorithm>
#include <array>
#include "outbox.hpp"
#include "text.hpp"
#include "triggers.hpp"
#include "write_input.hpp"

namespace actio::chat {
namespace {
using portus::Json;

bool optionalText(const Json& value, std::size_t max) {
    return value.is_null() || (value.is_string() && utf16Length(value.as_string()) <= max);
}

// Node's responseSchema. Unknown keys are allowed.
void requireProposal(const Json& reply) {
    constexpr std::array<std::string_view, 5> states{"disabled", "waiting", "busy", "skipped", "proposal"};
    const auto& id = reply.at("proposalId");
    const auto& stance = reply.at("stance");
    const bool lower = std::ranges::none_of(id.as_string(), [](char c) { return c >= 'A' && c <= 'F'; });
    // A present null differs from an absent key in zod.
    const bool nulls = std::ranges::any_of(std::array{"proposalId", "text", "stance", "sourceMessageId"}, [&](const char* key) {
        const auto* value = reply.find(key);
        return value && value->is_null();
    });
    if (std::ranges::find(states, textAt(reply, "status")) == states.end() || nulls
        || (!id.is_null() && !(allHex(id.as_string(), 64) && lower)) || !optionalText(reply.at("text"), 1200)
        || (!stance.is_null() && stance != "pro" && stance != "con") || !optionalText(reply.at("sourceMessageId"), 200))
        throw std::runtime_error("unexpected discussion reply");
}
}

bool earlier(const Json& a, const Json& b) {
    const auto order = localeCompare(textAt(a, "occurredAt"), textAt(b, "occurredAt"));
    return order ? order < 0 : localeCompare(textAt(a, "id"), textAt(b, "id")) < 0;
}

std::vector<Json> conversation(Tx& tx, std::string_view team, std::string_view channel) {
    auto messages = tx.all(team, "message");
    std::erase_if(messages, [&](const Json& message) { return textAt(message, "channelId") != channel; });
    std::ranges::stable_sort(messages, earlier);
    return messages;
}

std::vector<Json> conversation(Records& records, std::string_view team, std::string_view channel) {
    return records.transaction(team, [&](Tx& tx) { return conversation(tx, team, channel); });
}

bool discussionConfigured(const Services& services) {
    return !services.setting("DISCUTERE_URL").empty() && !services.setting("DISCUTERE_EXTERNAL_DISCUSSION_SECRET").empty();
}

void considerDiscussion(Records& records, const Remote& remote, const Json& connection, const Json& setting,
                        std::int64_t now) {
    if (!setting.at("enabled").as_bool() || !connection.at("enabled").as_bool()) return;
    if (!discussionConfigured(records.services()))
        throw ChatError("議論参加を利用できません。Diの接続設定が必要です", 503);
    const auto& team = textAt(connection, "teamId");
    const auto& platform = textAt(connection, "platform");
    const auto& channel = textAt(setting, "channelId");
    auto context = conversation(records, team, channel);
    std::erase_if(context, [](const Json& message) {
        return message.at("deleted").as_bool() || isBotCommand(textAt(message, "content"));
    });
    const auto byPerson = [](const Json& message) { return !message.at("bot").as_bool(); };
    const auto last = std::ranges::find_if(context.rbegin(), context.rend(), byPerson);
    if (last == context.rend() || textAt(*last, "occurredAt") < textAt(setting, "enabledAt")) return;
    const auto person = *last;

    // Keep whole messages, newest first, within the size Discutere accepts.
    std::size_t size = 0, kept = 0;
    for (auto message = context.rbegin(); message != context.rend(); ++message, ++kept) {
        const auto length = utf16Length(textAt(*message, "content"));
        if (size + length > 32000 || kept >= 80) break;
        size += length;
    }
    auto messages = Json::array();
    for (auto message = context.end() - static_cast<std::ptrdiff_t>(kept); message != context.end(); ++message) {
        const auto at = parseTime(textAt(*message, "occurredAt"));
        messages.push_back(Json::object({{"id", message->at("id")}, {"kind", byPerson(*message) ? "human" : "ai"},
            {"text", message->at("content")}, {"at", at ? Json(*at) : Json()}}));
    }
    const auto& services = records.services();
    const auto scene = operationId(team + ':' + platform + ':' + textAt(connection, "workspaceId") + ':' + channel);
    RemoteRequest request;
    request.bearer = services.setting("DISCUTERE_EXTERNAL_DISCUSSION_SECRET");
    request.contentType = "application/json";
    request.timeoutMs = 100'000;
    request.body = Json::object({{"scene", "actio:" + scene}, {"enabled", true}, {"messages", messages}}).dump();
    const auto response = send(remote, withoutSlash(services.setting("DISCUTERE_URL"))
        + "/internal/external-discussion/consider", request);
    if (!response.ok())
        throw ChatError("議論参加を利用できません (Di HTTP " + std::to_string(response.status) + ")", 503);
    const auto proposal = parseJson(response.body);
    requireProposal(proposal);
    if (proposal.at("status") != "proposal") return;
    if (textAt(proposal, "proposalId").empty() || trimmed(textAt(proposal, "text")).empty()
        || proposal.at("sourceMessageId") != person.at("id"))
        throw ChatError("Diの発言案が現在の会話に対応していません", 503);

    records.transaction(team, [&](Tx& tx) {
        const auto current = tx.get(team, "discussion-setting", channel);
        const auto active = tx.get(team, "connection", platform);
        if (!active.at("enabled").as_bool() || !current.at("enabled").as_bool()
            || current.at("revision") != setting.at("revision")) return;
        // People may have written while Discutere was thinking.
        const auto stored = conversation(tx, team, channel);
        const auto latest = std::ranges::find_if(stored.rbegin(), stored.rend(), [&](const Json& message) {
            return byPerson(message) && !message.at("deleted").as_bool() && !isBotCommand(textAt(message, "content"));
        });
        if (latest == stored.rend() || latest->at("id") != person.at("id")
            || latest->at("content") != person.at("content")) return;
        const auto key = "di-proposal:" + textAt(proposal, "proposalId");
        enqueue(tx, team, key, messageOperation(channel, "Di: " + textAt(proposal, "text")), now);
        tx.put(team, "discussion-delivery", operationId(key), Json::object({{"channelId", channel},
            {"sourceMessageId", person.at("id")}, {"sourceContent", person.at("content")},
            {"settingRevision", setting.at("revision")}, {"platform", platform}}), now);
    });
}
}
