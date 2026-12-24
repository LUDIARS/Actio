// Domain: external-modules
#include "ingestion.hpp"
#include <algorithm>
#include <cmath>
#include "discussion.hpp"
#include "intake_store.hpp"
#include "outbox.hpp"
#include "portus/util.hpp"
#include "text.hpp"

namespace actio::chat {
namespace {
using portus::Json;

// External user IDs are never stored; a person approves in the signed-in Web UI.
Json owned(const Json& message, const std::string& team) { return with(message, {{"teamId", team}, {"actorId", nullptr}}); }

// Follow the source of an explicit request before the request itself is received.
void refreshSource(IntakeStore& intakes, const Json& connection, Transport& transport, const Json& request, std::int64_t now) {
    if (truthy(request.at("error"))) throw std::runtime_error("invalid intake request");
    const auto& target = request.at("target");
    if (target.is_null()) return;
    const auto source = transport.sourceMessage(connection, textAt(target, "channelId"), textAt(target, "messageId"));
    intakes.receive(owned(source, textAt(connection, "teamId")),
        {textAt(connection, "backlogChannelId"), textAt(connection, "enabledAt"), false}, now);
}
}

bool ingestChannel(Records& records, const Json& connection, Transport& transport, const std::string& channel,
                   std::int64_t now) {
    const auto& team = textAt(connection, "teamId");
    const auto& backlog = textAt(connection, "backlogChannelId");
    const auto& enabledAt = textAt(connection, "enabledAt");
    const auto old = records.get(team, "cursor", channel);
    const auto page = transport.messages(connection, channel, old.at("value"));
    IntakeStore intakes(records);
    for (const auto& raw : page.messages) {
        const auto message = owned(raw, team);
        const auto& request = message.at("intakeRequest");
        if (textAt(message, "channelId") == backlog && !request.is_null() && textAt(message, "occurredAt") >= enabledAt) {
            try {
                refreshSource(intakes, connection, transport, request, now);
            } catch (const std::exception&) {
                // Cut off by the stop, not refused: the next start reads this page again.
                if (records.services().stopping()) throw;
                // Neither the source nor a provider error may be shown in the destination channel.
                Outbox(records).enqueue(team, "intake-rejected:" + textAt(message, "id"), messageOperation(channel,
                    textAt(message, "url") + "\n受付できません。同じ受付チャンネルの閲覧可能な投稿を、返信または正しいメッセージリンクで指定してください。"), now);
                continue;
            }
        }
        intakes.receive(message, {backlog, enabledAt}, now);
    }
    // Checking five stored messages at a time eventually finds old deletions too.
    auto saved = conversation(records, team, channel);
    std::erase_if(saved, [](const Json& message) { return message.at("deleted").as_bool(); });
    const auto offset = static_cast<std::size_t>(std::fmod(old.at("deletionOffset").as_number(),
        static_cast<double>(std::max<std::size_t>(saved.size(), 1))));
    std::vector<Json> check;
    std::vector<std::string> ids;
    for (auto i = offset; i < std::min(offset + 5, saved.size()); ++i) {
        check.push_back(saved[i]);
        ids.push_back(textAt(saved[i], "id"));
    }
    const auto deleted = transport.deleted(connection, channel, ids);
    for (const auto& message : check) {
        if (std::ranges::find(deleted, textAt(message, "id")) == deleted.end()) continue;
        intakes.receive(with(message, {{"content", ""}, {"attachments", Json::array()}, {"deleted", true}}),
                        {backlog, enabledAt}, now);
    }
    records.save(team, "cursor", channel, Json::object({{"value", page.cursor}, {"complete", page.complete},
        {"at", portus::iso_time(now)}, {"deletionOffset", offset + check.size()}}), now);
    return page.complete;
}
}
