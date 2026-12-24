// Domain: chat-integration
#include "slack_transport.hpp"
#include <algorithm>
#include <limits>
#include "portus/util.hpp"
#include "text.hpp"

namespace actio::chat {
namespace {
using portus::Json;

struct Place { std::string channel, thread; };

Place place(const std::string& id) {
    const auto parts = portus::split(id, '~');
    return {parts.empty() ? "" : parts[0], parts.size() > 1 ? parts[1] : ""};
}

// The timestamp half of "channel:timestamp".
std::string timestampOf(const std::string& id) {
    const auto parts = portus::split(id, ':');
    return parts.size() > 1 ? parts[1] : "";
}

double seconds(const std::string& timestamp) { return toNumber(timestamp).value_or(std::numeric_limits<double>::quiet_NaN()); }

const char* historyMethod(const Place& target) { return target.thread.empty() ? "conversations.history" : "conversations.replies"; }

Json historyRequest(const Place& target) {
    auto body = Json::object({{"channel", target.channel}});
    if (!target.thread.empty()) body.set("ts", target.thread);
    return body;
}

std::string nextCursor(const Json& page) { return textAt(page.at("response_metadata"), "next_cursor"); }

std::string sprintTopic(const Json& connection, const Json& payload) {
    return "actio-sprint:" + textAt(connection, "teamId") + ':' + textAt(payload, "sprintId");
}

Json incoming(const Json& message, const std::string& workspace, const std::string& id, const Place& target) {
    const auto& ts = textAt(message, "ts");
    const auto& content = message.at("text");
    auto attachments = Json::array();
    for (const auto& file : message.at("files").items()) {
        if (!truthy(file.at("permalink"))) continue;
        const auto& name = file.at("name");
        attachments.push_back(Json::object({{"name", name.is_null() ? Json("添付") : name}, {"url", file.at("permalink")}}));
    }
    const auto& edited = message.at("edited");
    return Json::object({{"id", target.channel + ':' + ts}, {"channelId", id},
        {"parentId", target.thread.empty() ? Json() : Json(target.channel)},
        {"content", content.is_null() ? Json("") : content},
        {"bot", truthy(message.at("bot_id")) || message.at("subtype") == "bot_message"}, {"deleted", false},
        {"occurredAt", isoTime(seconds(ts) * 1000)},
        {"editedAt", truthy(edited) ? Json(isoTime(seconds(textAt(edited, "ts")) * 1000)) : Json()},
        {"url", "https://app.slack.com/client/" + portus::percent_encode_component(workspace) + '/' + target.channel
            + "/thread/" + target.channel + '-' + (target.thread.empty() ? ts : target.thread)},
        {"attachments", attachments}});
}
}

Json SlackTransport::channel(const std::string& id) {
    auto info = api_.slack("conversations.info", Json::object({{"channel", place(id).channel}})).at("channel");
    if (truthy(info.at("is_private")) || truthy(info.at("is_shared")))
        throw ChatError("非公開・外部共有SlackチャンネルはWebログの権限対応が必要です", 400);
    return info;
}

void SlackTransport::validate(const Json& connection) { channel(textAt(connection, "backlogChannelId")); }

std::vector<std::string> SlackTransport::threads(const Json&, const std::string& id) {
    channel(id);
    std::vector<std::string> threads;
    std::string cursor;
    for (int page = 0; page < 100; ++page) {
        const auto result = api_.slack("conversations.history", Json::object({{"channel", id}, {"limit", 100}, {"cursor", cursor}}));
        for (const auto& message : result.at("messages").items()) {
            const auto thread = id + '~' + textAt(message, "ts");
            if (truthy(message.at("reply_count")) && std::ranges::find(threads, thread) == threads.end()) threads.push_back(thread);
        }
        cursor = nextCursor(result);
        if (cursor.empty()) {
            if (truthy(result.at("has_more"))) break;
            return threads;
        }
    }
    throw ChatError("Slackスレッド履歴の取込が完了していません", 503);
}

MessagePage SlackTransport::messages(const Json& connection, const std::string& id, const Json& stored) {
    channel(id);
    const auto target = place(id);
    const auto cursor = truthy(stored) ? parseJson(stored.as_string())
                                       : Json::object({{"last", "0"}, {"next", ""}, {"high", "0"}});
    auto body = with(historyRequest(target), {{"oldest", cursor.at("last")}, {"inclusive", true}, {"limit", 100}});
    if (truthy(cursor.at("next"))) body.set("cursor", cursor.at("next"));
    const auto page = api_.slack(historyMethod(target), body);
    auto high = textAt(cursor, "high");
    for (const auto& message : page.at("messages").items()) {
        if (seconds(textAt(message, "ts")) > seconds(high)) high = textAt(message, "ts");
    }
    const auto next = nextCursor(page);
    if (truthy(page.at("has_more")) && next.empty()) throw std::runtime_error("Slack pagination incomplete");
    MessagePage result;
    result.complete = next.empty();
    result.cursor = (next.empty() ? Json::object({{"last", high}, {"next", ""}, {"high", high}})
                                  : with(cursor, {{"next", next}, {"high", high}})).dump();
    for (const auto& message : page.at("messages").items()) {
        if (target.thread.empty() || textAt(message, "ts") != target.thread)
            result.messages.push_back(incoming(message, textAt(connection, "workspaceId"), id, target));
    }
    return result;
}

std::vector<std::string> SlackTransport::deleted(const Json&, const std::string& id, const std::vector<std::string>& ids) {
    const auto target = place(id);
    std::vector<std::string> removed;
    for (const auto& message : ids) {
        const auto ts = timestampOf(message);
        const auto result = api_.slack(historyMethod(target), with(historyRequest(target),
            {{"oldest", ts}, {"latest", ts}, {"inclusive", true}, {"limit", 1}}));
        if (std::ranges::none_of(result.at("messages").items(), [&](const Json& entry) { return textAt(entry, "ts") == ts; }))
            removed.push_back(message);
    }
    return removed;
}

std::string SlackTransport::post(const std::string& id, const Json& operation, const std::string& text) {
    const auto target = place(id);
    const auto me = textAt(api_.slack("auth.test", Json::object()), "user_id");
    const auto created = parseTime(textAt(operation, "createdAt")).value_or(std::numeric_limits<double>::quiet_NaN());
    const auto oldest = Json(created / 1000 - 1).dump();
    std::string first;
    const auto pieces = splitChatText(text, 2800);
    for (std::size_t index = 0; index < pieces.size(); ++index) {
        const auto marker = "[actio:" + textAt(operation, "id") + ':' + std::to_string(index) + ']';
        std::string cursor, found;
        bool exhausted = false;
        for (int page = 0; page < 30 && !exhausted; ++page) {
            const auto result = api_.slack(historyMethod(target), with(historyRequest(target),
                {{"oldest", oldest}, {"limit", 100}, {"cursor", cursor}}));
            for (const auto& message : result.at("messages").items()) {
                if (textAt(message, "user") != me || !textAt(message, "text").ends_with(marker)) continue;
                found = textAt(message, "ts");
                break;
            }
            cursor = nextCursor(result);
            exhausted = !found.empty() || (cursor.empty() && !truthy(result.at("has_more")));
        }
        if (!exhausted) throw ChatError("Slack配送結果の照合が未完了です", 503);
        if (found.empty()) {
            if (operation.at("state") != "queued")
                throw ChatError("Slackの投稿結果が不明です。再送せず確認を待っています", 503);
            auto body = Json::object({{"channel", target.channel}});
            if (!target.thread.empty()) body.set("thread_ts", target.thread);
            found = textAt(api_.slack("chat.postMessage", with(std::move(body), {{"text", pieces[index] + "\n\n" + marker},
                {"mrkdwn", false}, {"unfurl_links", false}, {"unfurl_media", false}})), "ts");
        }
        if (first.empty()) first = target.channel + ':' + found;
    }
    return first;
}

std::string SlackTransport::createChannel(const Json& operation, const std::string& topic) {
    const auto name = "actio-" + textAt(operation, "id");
    std::string cursor, matched;
    bool complete = false;
    for (int page = 0; page < 100 && !complete; ++page) {
        const auto result = api_.slack("conversations.list", Json::object({{"limit", 100}, {"cursor", cursor},
            {"exclude_archived", false}, {"types", "public_channel"}}));
        for (const auto& entry : result.at("channels").items()) {
            if (textAt(entry, "name") != name) continue;
            matched = textAt(entry, "id");
            break;
        }
        cursor = nextCursor(result);
        complete = !matched.empty() || cursor.empty();
    }
    if (!complete) throw ChatError("Slackチャンネルの照合が未完了です", 503);
    if (matched.empty()) {
        if (operation.at("state") != "queued") throw ChatError("Slackチャンネル作成結果が不明です", 503);
        matched = textAt(api_.slack("conversations.create", Json::object({{"name", name}, {"is_private", false}})).at("channel"), "id");
    }
    api_.slack("conversations.setTopic", Json::object({{"channel", matched}, {"topic", topic}}));
    return matched;
}

std::string SlackTransport::deliver(const Json& connection, const Json& operation) {
    const auto& payload = operation.at("payload");
    const auto& kind = textAt(payload, "kind");
    if (kind == "channel") return createChannel(operation, sprintTopic(connection, payload));
    const auto& id = textAt(payload, "channelId");
    const auto home = channel(id);
    if (kind == "archive") {
        if (textAt(home.at("topic"), "value") != sprintTopic(connection, payload))
            throw ChatError("Actio管理外のSlackチャンネルです", 400);
        if (!truthy(home.at("is_archived")))
            api_.slack("conversations.archive", Json::object({{"channel", home.at("id")}}));
        return textAt(home, "id");
    }
    if (kind == "thread") {
        const auto ts = timestampOf(textAt(payload, "messageId"));
        if (ts.empty()) throw ChatError("Slack親投稿IDが不正です", 400);
        const auto thread = textAt(home, "id") + '~' + ts;
        post(thread, operation, "内容確認のスレッドです。補足・回答はここへ投稿してください。");
        return thread;
    }
    return post(id, operation, textAt(payload, "text"));
}
}
