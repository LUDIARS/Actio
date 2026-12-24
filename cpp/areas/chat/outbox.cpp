// Domain: chat-integration
#include "outbox.hpp"
#include <algorithm>
#include "portus/crypto.hpp"
#include "portus/util.hpp"
#include "text.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:426231d7 */
#include "contracts/delivery_contract.hpp" /* augur-inject:contract-predicate:70208a15 */

namespace actio::chat {
using portus::Json;

std::string operationId(std::string_view key) { return portus::hex(portus::sha256(key)).substr(0, 32); }

Json messageOperation(std::string_view channel, std::string text) {
    return Json::object({{"kind", "message"}, {"channelId", channel}, {"text", std::move(text)}});
}

void enqueue(Tx& tx, std::string_view team, std::string_view key, const Json& payload, std::int64_t now) {
    const auto id = operationId(key);
    if (!tx.get(team, "outbox", id).is_null()) return;
    tx.put(team, "outbox", id, Json::object({{"id", id}, {"teamId", team}, {"payload", payload}, {"state", "queued"},
        {"resultId", nullptr}, {"lastError", nullptr}, {"createdAt", portus::iso_time(now)}}), now, "queued");
}

std::string stateAfterFailure(const DeliveryFailure& failure) { return ::augur::invoke_observed(::augur::ContractSpec{"C-262", "9276af98", "areas/chat/outbox.cpp:24"}, actio::chat::contracts::delivery_failure, [&]() -> std::string { /* augur-inject:contract-wrap:9276af98 */ return failure.refused ? "failed" : "unknown"; }, failure); /* augur-inject:contract-end:9276af98 */ }

void Outbox::enqueue(std::string_view team, std::string_view key, const Json& payload, std::int64_t now) {
    records_.transaction(team, [&](Tx& tx) { chat::enqueue(tx, team, key, payload, now); });
}

std::vector<Json> Outbox::pending(std::string_view team) {
    auto operations = records_.catalog(team, "outbox");
    std::erase_if(operations, [](const Json& operation) {
        const auto& state = textAt(operation, "state");
        return state != "queued" && state != "sending" && state != "unknown";
    });
    std::ranges::stable_sort(operations, [](const Json& a, const Json& b) {
        const auto order = localeCompare(textAt(a, "createdAt"), textAt(b, "createdAt"));
        return order ? order < 0 : localeCompare(textAt(a, "id"), textAt(b, "id")) < 0;
    });
    return operations;
}

Json Outbox::claim(const Json& operation, std::int64_t now) {
    const auto& team = textAt(operation, "teamId");
    const auto& id = textAt(operation, "id");
    return records_.transaction(team, [&](Tx& tx) {
        const auto current = tx.get(team, "outbox", id);
        const auto& state = textAt(current, "state");
        if (current.is_null() || state == "sent" || state == "failed") return Json();
        tx.put(team, "outbox", id, with(current, {{"state", "sending"}}), now, "sending");
        return current;
    });
}

void Outbox::sent(const Json& operation, std::string_view result, std::int64_t now) {
    const auto& team = textAt(operation, "teamId");
    const auto& id = textAt(operation, "id");
    records_.transaction(team, [&](Tx& tx) {
        const auto current = tx.get(team, "outbox", id);
        if (current.is_null() || current.at("state") == "sent") return;
        tx.put(team, "outbox", id, with(current, {{"state", "sent"}, {"resultId", result}, {"lastError", nullptr}}), now, "sent");
        const auto& payload = operation.at("payload");
        const auto& kind = textAt(payload, "kind");
        if (kind == "thread") {
            const auto intake = tx.get(team, "intake", textAt(payload, "intakeId"));
            if (!intake.is_null()) tx.put(team, "intake", textAt(intake, "id"), with(intake, {{"threadId", result}}), now,
                                          textAt(intake, "state"), intake.at("revision").as_number());
        } else if (kind == "channel" || kind == "archive") {
            const auto surface = tx.get(team, "surface", textAt(payload, "sprintId"));
            if (!surface.is_null()) tx.put(team, "surface", textAt(surface, "sprintId"), with(surface, {{"channelId", result},
                {"state", kind == "archive" ? "archived" : "active"}, {"lastError", nullptr}}), now);
        }
    });
}

void Outbox::failed(const Json& operation, const DeliveryFailure& failure, std::int64_t now) {
    const auto& team = textAt(operation, "teamId");
    const auto& id = textAt(operation, "id");
    records_.transaction(team, [&](Tx& tx) {
        const auto current = tx.get(team, "outbox", id);
        if (current.is_null() || current.at("state") == "sent") return;
        const auto state = stateAfterFailure(failure);
        tx.put(team, "outbox", id, with(current, {{"state", state}, {"lastError", failure.message}}), now, state);
    });
}
}
