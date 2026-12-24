// Domain: external-modules
#include "cycle.hpp"
#include <algorithm>
#include "discussion.hpp"
#include "ingestion.hpp"
#include "intake_store.hpp"
#include "outbox.hpp"
#include "portus/util.hpp"
#include "sprint_publication.hpp"
#include "text.hpp"

namespace actio::chat {
namespace {
using portus::Json;

// Publishes every open or not yet archived sprint. Empty when the phases cannot be read.
std::optional<bool> publishSprints(const Cycle& cycle, const std::string& team) {
    auto sprints = cycle.phases.candidates(team);
    for (const auto& surface : cycle.records.catalog(team, "surface")) {
        const auto& id = textAt(surface, "sprintId");
        if (surface.at("state") != "archived" && std::ranges::find(sprints, id) == sprints.end()) sprints.push_back(id);
    }
    if (!sprints.empty() && !cycle.phases.view) return std::nullopt;
    bool active = false;
    for (const auto& sprint : sprints) {
        const auto view = cycle.phases.view(team, sprint);
        active = active || view.at("sprint").at("status") == "active";
        publishSprint(cycle.records, cycle.connection, view, cycle.now(), cycle.webUrl);
    }
    return active;
}

void reportNoSprint(const Cycle& cycle, const std::string& team) {
    const auto clock = localClock(cycle.now(), textAt(cycle.connection, "timezone"));
    if (clock.time < textAt(cycle.connection, "dailyAt")) return;
    Outbox(cycle.records).enqueue(team, "no-active:" + team + ':' + clock.date,
        messageOperation(textAt(cycle.connection, "backlogChannelId"), clock.date
            + ": 活動中のスプリントはありません。目標・タスク・期日を計画してください。\n" + cycle.webUrl
            + "/tasks/planning?teamId=" + portus::percent_encode_component(team)), cycle.now());
}

void joinDiscussion(const Cycle& cycle, const std::string& team, const Json& setting, const std::string& channel) {
    Json error;
    try {
        considerDiscussion(cycle.records, cycle.remote, cycle.connection, setting, cycle.now());
    } catch (const std::exception&) {
        // Cut off by the stop: the next start asks again.
        if (cycle.records.services().stopping()) throw;
        error = "Diの議論参加を利用できません。接続・資格情報・Diの稼働状態を確認してください";
    }
    cycle.records.save(team, "discussion-health", channel,
        Json::object({{"error", error}, {"at", portus::iso_time(cycle.now())}}), cycle.now());
}

// False when the lease was lost.
bool importChannels(const Cycle& cycle, const std::string& team) {
    const auto surfaces = cycle.records.catalog(team, "surface");
    std::vector<std::string> roots{textAt(cycle.connection, "backlogChannelId")};
    for (const auto& surface : surfaces) {
        if (truthy(surface.at("channelId"))) roots.push_back(textAt(surface, "channelId"));
    }
    for (const auto& root : roots) {
        if (!cycle.ownsLease()) return false;
        auto channels = cycle.transport.threads(cycle.connection, root);
        channels.insert(channels.begin(), root);
        const bool closed = std::ranges::any_of(surfaces, [&](const Json& surface) {
            return textAt(surface, "channelId") == root && surface.at("state") != "active";
        });
        bool complete = true;
        for (const auto& channel : channels) {
            if (!cycle.ownsLease()) return false;
            cycle.records.save(team, "channel", channel, Json::object({{"id", channel},
                {"parentId", channel == root ? Json() : Json(root)}}), cycle.now());
            const bool caughtUp = ingestChannel(cycle.records, cycle.connection, cycle.transport, channel, cycle.now());
            complete = complete && caughtUp;
            const auto setting = cycle.records.get(team, "discussion-setting", channel);
            if (caughtUp && setting.at("enabled").as_bool() && !closed) joinDiscussion(cycle, team, setting, channel);
        }
        for (const auto& surface : surfaces) {
            if (textAt(surface, "channelId") != root) continue;
            cycle.records.save(team, "surface", textAt(surface, "sprintId"), with(surface, {{"logCaughtUp", complete}}), cycle.now());
            break;
        }
    }
    return true;
}

bool reviewIntakes(const Cycle& cycle, const std::string& team) {
    const auto intakes = cycle.records.catalog(team, "intake");
    const auto titles = cycle.records.transaction(team, [&](Tx& tx) {
        std::vector<std::string> result;
        for (const auto& row : tx.query("SELECT title FROM tasks WHERE team_id=$1 AND lane='backlog' LIMIT 100 FOR UPDATE",
                                        {team}, 100)) result.push_back(row.at(0).value());
        return result;
    });
    IntakeStore store(cycle.records);
    for (const auto& intake : intakes) {
        if (intake.at("state") != "checking" || !truthy(intake.at("threadId"))) continue;
        if (!cycle.ownsLease()) return false;
        const auto& id = textAt(intake, "id");
        const auto revision = intake.at("revision").as_number();
        Json review, error;
        try {
            review = cycle.reviewer.review(textAt(intake, "content"), titles);
        } catch (const std::exception&) {
            error = "内容審査を利用できません。人間による内容確認が必要です";
        }
        store.review(team, id, revision, review, error, cycle.now());
    }
    return true;
}
}

void runChatConnection(const Cycle& cycle) {
    const auto& team = textAt(cycle.connection, "teamId");
    cycle.transport.validate(cycle.connection);
    if (publishSprints(cycle, team) == false) reportNoSprint(cycle, team);
    if (!importChannels(cycle, team) || !reviewIntakes(cycle, team)) return;
    deliverPending(cycle.records, cycle.connection, cycle.transport, cycle.now, cycle.ownsLease);
}
}
