// Domain: external-modules
#include "delivery.hpp"
#include <algorithm>
#include "discussion.hpp"
#include "ingestion.hpp"
#include "outbox.hpp"
#include "text.hpp"
#include "triggers.hpp"

namespace actio::chat {
namespace {
using portus::Json;

// Every log of the channel and its threads was read to the end after the archive was requested.
bool logsComplete(Records& records, const std::string& team, const Json& operation) {
    const auto& root = operation.at("payload").at("channelId");
    const auto requested = parseTime(textAt(operation, "createdAt"));
    bool any = false;
    for (const auto& channel : records.allForTeam(team, "channel")) {
        if (channel.at("id") != root && channel.at("parentId") != root) continue;
        any = true;
        const auto cursor = records.get(team, "cursor", textAt(channel, "id"));
        const auto at = parseTime(textAt(cursor, "at"));
        if (!cursor.at("complete").as_bool() || !at || !requested || *at < *requested) return false;
    }
    return any;
}

// A proposal is only sent while the message it answers is still the latest one and the setting is unchanged.
bool proposalCurrent(Records& records, const std::string& team, const Json& discussion) {
    const auto& channel = textAt(discussion, "channelId");
    const auto setting = records.get(team, "discussion-setting", channel);
    const auto messages = conversation(records, team, channel);
    const auto latest = std::ranges::find_if(messages.rbegin(), messages.rend(), [](const Json& message) {
        return !message.at("deleted").as_bool() && !message.at("bot").as_bool() && !isBotCommand(textAt(message, "content"));
    });
    return setting.at("enabled").as_bool() && setting.at("revision") == discussion.at("settingRevision")
        && latest != messages.rend() && latest->at("id") == discussion.at("sourceMessageId")
        && latest->at("content") == discussion.at("sourceContent");
}
}

void deliverPending(Records& records, const Json& connection, Transport& transport, const Now& now,
                    const OwnsLease& ownsLease) {
    const auto& team = textAt(connection, "teamId");
    Outbox outbox(records);
    for (const auto& operation : outbox.pending(team)) {
        if (!ownsLease()) return;
        if (!records.get(team, "connection", textAt(connection, "platform")).at("enabled").as_bool()) return;
        const auto& id = textAt(operation, "id");
        if (operation.at("payload").at("kind") == "archive" && !logsComplete(records, team, operation)) continue;
        const auto discussion = records.get(team, "discussion-delivery", id);
        if (!discussion.is_null() && operation.at("state") == "queued") {
            // People may have replied while Discutere was thinking.
            ingestChannel(records, connection, transport, textAt(discussion, "channelId"), now());
            if (!proposalCurrent(records, team, discussion)) {
                records.save(team, "outbox", id, with(operation, {{"state", "failed"},
                    {"lastError", "会話または参加設定が更新されたため発言案を取り消しました"}}), now(), "failed");
                continue;
            }
        }
        const auto claimed = outbox.claim(operation, now());
        if (claimed.is_null()) continue;
        try {
            outbox.sent(claimed, transport.deliver(connection, claimed), now());
        } catch (const ChatError& error) {
            outbox.failed(claimed, {error.what(), error.status == 400}, now());
        } catch (const std::exception& error) {
            outbox.failed(claimed, {error.what()}, now());
        }
    }
}
}
