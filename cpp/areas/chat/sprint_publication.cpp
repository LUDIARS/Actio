// Domain: external-modules
#include "sprint_publication.hpp"
#include "outbox.hpp"
#include "portus/util.hpp"
#include "text.hpp"

namespace actio::chat {
namespace {
using portus::Json;

std::string orElse(const Json& value, const char* fallback) {
    return truthy(value) ? value.is_string() ? value.as_string() : value.dump() : fallback;
}
}

std::string sprintSummary(const Json& view, std::string_view webUrl, std::string_view heading) {
    const auto& sprint = view.at("sprint");
    const auto& tasks = view.at("tasks").items();
    const auto& ends = textAt(sprint, "endsOn");
    std::string text(heading);
    const auto line = [&](const std::string& value) { text += '\n' + value; };
    line(textAt(sprint, "name") + " / " + textAt(view.at("state"), "phase"));
    line("目標: " + orElse(sprint.at("goal"), "未設定"));
    line("期間: " + textAt(sprint, "startsOn") + " 〜 " + ends);
    line("期日: " + ends);
    line("タスク一覧 (" + std::to_string(tasks.size()) + "件):");
    for (const auto& task : tasks) {
        const auto& deadline = task.at("deadline");
        const auto due = deadline.is_null() ? std::string("未設定") : isoTime(deadline.as_number() * 1000).substr(0, 10);
        line("・[" + textAt(task, "status") + "] " + textAt(task, "title") + " / 担当: "
            + orElse(task.at("assigneeId"), "未設定") + " / 期日: " + due + "\n  完了証跡: "
            + orElse(task.at("completionEvidence"), "未記入"));
    }
    line("直近のレビュー・評価・判断:");
    std::size_t shown = 0;
    for (const auto& entry : view.at("history").items()) {
        if (++shown > 5) break;
        line("・" + textAt(entry, "phase") + " / " + textAt(entry, "action") + ": " + textAt(entry, "reason"));
    }
    line("振り返り: " + orElse(view.at("retrospective"), "未記入"));
    line("確認・操作: " + std::string(webUrl) + "/tasks/planning?teamId="
        + portus::percent_encode_component(textAt(sprint, "teamId")) + "&sprintId="
        + portus::percent_encode_component(textAt(sprint, "id")));
    return text;
}

void publishSprint(Records& records, const Json& connection, const Json& view, std::int64_t now, std::string_view webUrl) {
    const auto& team = textAt(connection, "teamId");
    const auto& sprint = view.at("sprint");
    const auto& id = textAt(sprint, "id");
    const auto& status = textAt(sprint, "status");
    const auto key = [&](const char* kind) { return std::string(kind) + ':' + team + ':' + id; };
    records.transaction(team, [&](Tx& tx) {
        auto surface = tx.get(team, "surface", id);
        if (surface.is_null()) {
            // Sprints closed before the chat existed are not provisioned after the fact.
            if (status != "active") return;
            tx.put(team, "surface", id, Json::object({{"teamId", team}, {"sprintId", id}, {"channelId", nullptr},
                {"state", "pending"}, {"lastRevision", -1}, {"lastError", nullptr}, {"logCaughtUp", false}}), now);
            enqueue(tx, team, key("sprint-channel"), Json::object({{"kind", "channel"}, {"sprintId", id},
                {"name", "sprint-" + textAt(sprint, "name")}}), now);
            return;
        }
        const auto channel = textAt(surface, "channelId");
        if (channel.empty() || surface.at("state") == "archived") return;
        const auto& revision = view.at("state").at("revision");
        if (surface.at("lastRevision") != revision) {
            enqueue(tx, team, key("sprint-phase") + ':' + revision.dump(), messageOperation(channel,
                sprintSummary(view, webUrl, "スプリント更新・レビュー／評価／振り返り")), now);
            surface = with(surface, {{"lastRevision", revision}});
            tx.put(team, "surface", id, surface, now);
        }
        if (status == "closed") {
            const auto finalKey = key("sprint-final");
            enqueue(tx, team, finalKey, messageOperation(channel, sprintSummary(view, webUrl, "終了サマリ")), now);
            tx.put(team, "surface", id, with(surface, {{"state", "archive_pending"}}), now);
            const auto summary = tx.get(team, "outbox", operationId(finalKey));
            const auto& posted = textAt(summary, "resultId");
            const bool logged = !posted.empty() && !tx.get(team, "message", posted).is_null();
            if (surface.at("logCaughtUp").as_bool() && summary.at("state") == "sent" && logged)
                enqueue(tx, team, key("sprint-archive"), Json::object({{"kind", "archive"}, {"sprintId", id},
                    {"channelId", channel}}), now);
            return;
        }
        const auto& timezone = textAt(connection, "timezone");
        const auto clock = localClock(now, timezone);
        if (status == "active" && clock.time >= textAt(connection, "dailyAt"))
            enqueue(tx, team, key("sprint-daily") + ':' + clock.date + ':' + textAt(connection, "platform") + ':' + channel,
                messageOperation(channel, sprintSummary(view, webUrl, clock.date + " 朝のスプリントサマリ (" + timezone + ")")), now);
    });
}
}
