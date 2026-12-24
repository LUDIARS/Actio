// Domain: sprint-human-gates
#include "cycle.hpp"
#include <set>
#include <stdexcept>
#include "../store/persist.hpp"
#include "../store/phases.hpp"
#include "../../dialogue/admins.hpp"
#include "../../dialogue/client.hpp"
#include "actio/log.hpp"

namespace actio::sprint {
using portus::Json;
namespace {
std::set<std::string> chatTeams(Call& call) {
    const auto rows = transact(call, {"chat-catalog"}, TaskLock::None, [](Gate& gate) {
        return gate.all("SELECT body FROM task_chat_records WHERE kind = 'connection' ORDER BY team_id, id", {});
    });
    std::set<std::string> teams;
    for (const auto& row : rows) teams.insert(Json::parse(row.at("body").as_string()).at("teamId").as_string());
    return teams;
}

Outcome handleEvent(Call& call, const DiscordIdentity& identity, const std::map<std::string, std::string>& admins, const Json& event) {
    const auto id = "cc:" + event.at("eventId").as_string();
    if (const auto prior = eventOutcome(call, id)) return *prior;
    const auto& team = event.at("teamId").as_string();
    const auto& sprint = event.at("sprintId").as_string();
    if (event.at("dialogueKey") != Json(dialogueKey(team, sprint)))
        return rejectExternal(call, team, sprint, id, "会話の対象が一致しません。Actio の最新フェーズを確認してください");
    // The member order is part of the stored request hash.
    const auto decision = Json::object({{"eventId", id}, {"action", event.at("action")}, {"expectedRevision", event.at("revision")},
        {"sourceFingerprint", event.at("sourceFingerprint")}, {"reason", event.at("reason")}, {"taskIds", event.at("taskIds")}});
    const auto& discordId = event.at("actor").at("discordUserId").as_string();
    std::optional<std::string> actor;
    std::string refusal = "Discord と Cernere の本人連携を確認できません。Actio にログインして /tasks/planning から判断してください";
    call.releaseDb();
    try {
        actor = identity(call, discordId);
    } catch (const std::exception&) {
        if (call.services.stopping()) throw;  // A stop is no answer, and a stored refusal would be final.
        refusal = "Cernere の本人照合を利用できません。Actio にログインして /tasks/planning から判断してください（接続設定・identity_claims の discord_id 宣言を確認）";
    }
    if (actor && !actor->empty()) return decidePhaseOnce(call, team, sprint, *actor, decision, true);
    // Concordia vouches for the Discord account, so a configured administrator decides without a leader row. Only the
    // alias is stored.
    if (const auto admin = admins.find(discordId); admin != admins.end())
        return decidePhaseOnce(call, team, sprint, "cc-admin:" + admin->second, decision, false);
    return rejectExternal(call, team, sprint, id, refusal);
}

void observeSprints(Call& call, const std::set<std::string>& excluded) {
    const auto sprints = observedSprints(call);
    call.releaseDb();
    for (const auto& [team, sprint] : sprints) {
        if (call.services.stopping()) return;
        if (excluded.contains(team)) continue;
        try {
            auto step = jobStep(call.services);
            viewPhase(step, team, sprint);
        } catch (const std::exception& error) {
            logWarn(std::string("[sprint-gates] スプリント状態を更新できません: ") + error.what());
        }
    }
}

std::vector<Json> pendingRows(Call& call, const std::set<std::string>& excluded) {
    auto rows = outboxRows(call);
    std::erase_if(rows, [&](const Json& row) { return excluded.contains(row.at("teamId").as_string()); });
    return rows;
}

DialogueClient connect(Call& call, const std::vector<Json>& pending) {
    try {
        return DialogueClient(call, call.services.setting("CONCORDIA_URL"));
    } catch (const std::runtime_error& invalid) {
        call.releaseDb();
        for (const auto& row : pending) {
            auto step = jobStep(call.services);
            recordDelivery(step, row, "failed", nullable(row.at("threadUrl")), invalid.what());
        }
        throw;
    }
}

std::optional<Json> readPayload(Services& services, const Json& row) {
    portus::JsonParseLimits limits;
    limits.lone_surrogates = portus::JsonLoneSurrogate::keep;  // A shortened title may end in half a pair.
    auto step = jobStep(services);
    const auto payload = outboxPayload(step, row);
    if (!payload) return std::nullopt;
    return Json::parse(*payload, limits);
}

void publishAll(Call& call, DialogueClient& client, const std::vector<Json>& pending) {
    call.releaseDb();
    for (const auto& row : pending) {
        if (call.services.stopping()) return;
        std::optional<Json> payload;
        Delivery delivery{"failed", nullable(row.at("threadUrl")), "スプリント通知の本文が大きすぎるため送れません"};
        try {
            payload = readPayload(call.services, row);
            if (!payload) continue;  // Changed since the pass began. The next one sends the new revision.
        } catch (const std::length_error&) {
            // One oversized conversation must not hold up the others.
        }
        try {
            if (payload) delivery = client.publish(*payload);
        } catch (const std::runtime_error& error) {
            if (call.services.stopping()) throw;
            // The answer was lost or unusable, so whether people saw it is unknown. The next pass sends it again.
            delivery = {"unknown", nullable(row.at("threadUrl")), error.what()};
        }
        auto step = jobStep(call.services);
        recordDelivery(step, row, delivery.status, delivery.threadUrl, delivery.lastError);
    }
}
}

void runSprintGates(Call& call, const DiscordIdentity& identity) {
    const auto& setting = call.services.setting;
    if (setting("CONCORDIA_URL").empty() || setting("ACTIO_CHAT_MODE") == "discord") return;
    // A stop ends the pass between two steps. Whatever is not confirmed yet comes again after the next start.
    const auto excluded = chatTeams(call);
    observeSprints(call, excluded);
    const auto pending = pendingRows(call, excluded);
    auto client = connect(call, pending);
    publishAll(call, client, pending);
    if (call.services.stopping()) return;
    const auto admins = parseCcAdmins(setting("ACTIO_SPRINT_CC_ADMINS"));
    for (const auto& event : client.events()) {
        if (call.services.stopping()) return;
        const auto& id = event.at("eventId").as_string();
        if (excluded.contains(event.at("teamId").as_string())) {
            client.acknowledge(id, "rejected", "通常チャンネルへ移行済みです。Actioで最新状態を確認してください");
            continue;
        }
        // The outcome is stored before the confirmation, so a lost confirmation only repeats the same answer.
        auto step = jobStep(call.services);
        const auto outcome = handleEvent(step, identity, admins, event);
        step.releaseDb();
        client.acknowledge(id, outcome.outcome, outcome.reason);
    }
}
}
