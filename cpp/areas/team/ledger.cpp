#include "actio/team/ledger.hpp"
#include <cstdio>
#include "service_post.hpp"
#include "text.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:692555a2 */
#include "contracts/ledger_event_contract.hpp" /* augur-inject:contract-predicate:e45f7d88 */

namespace actio::team {
namespace {
using portus::Json;
constexpr std::size_t title_limit = 200;

std::string clipTitle(const std::string& title) {
    auto clipped = clipUtf16(title, title_limit);
    if (clipped != title) clipped += "…";
    return clipped;
}

void warn(const std::string& label, const std::string& reason) {
    std::fprintf(stderr, "[cc-ledger] %s を Cc に記録できませんでした: %s\n", label.c_str(), reason.c_str());
}

void send(const Services& services, const Json& event, const std::string& label) {
    const auto base = serviceBase(services, "CONCORDIA_URL");
    if (base.empty()) {
        std::fprintf(stderr, "[cc-ledger] CONCORDIA_URL が未設定のため %s を Cc に記録できません\n", label.c_str());
        return;
    }
    try {
        postToService(services, base + "/v1/management/events", event, "Concordia");
    } catch (const std::exception& error) {
        warn(label, error.what());
    }
}
}

void recordLedgerEvent(Services& services, Json event) {
    if (event.is_null()) return;
    const auto label = event.at("source").as_string() + ':' + event.at("kind").as_string();
    const bool queued = services.defer("cc-ledger", std::chrono::seconds(15), [event = std::move(event), label](Call& call) {
        send(call.services, event, label);
    });
    if (!queued) warn(label, "too many events are waiting");
}

Json taskStatusLedgerEvent(const Json& before, const Json& after, std::string_view origin) { return ::augur::invoke_observed(::augur::ContractSpec{"C-190", "32bb2b73", "areas/team/ledger.cpp:44"}, actio::contracts::ledger_event, [&]() -> Json { /* augur-inject:contract-wrap:32bb2b73 */
    const auto& previous = before.at("status").as_string();
    const auto& status = after.at("status").as_string();
    const auto& project = after.at("projectId").as_string();
    const auto updated = epochMillis(after.at("updatedAt").as_string());
    if (previous == status || !ledgerProjectCode(project) || !updated) return {};
    const auto& id = after.at("id").as_string();
    const auto& source = after.at("source").as_string();
    const auto& reference = after.at("sourceRef").as_string();
    std::string provenance;
    if (!source.empty()) provenance = " (起点 " + source + (reference.empty() ? "" : " " + reference) + ")";
    return Json::object({
        {"event_key", "at:task-status:" + id + ':' + status + ':' + std::to_string(*updated)},
        {"source", "at"},
        {"kind", "task-status"},
        {"project_code", project},
        {"target_key", "actio-task:" + id},
        {"origin", origin},
        {"summary", "Actio のタスクの状態 " + previous + " → " + status + ": "
            + clipTitle(after.at("title").as_string()) + provenance},
    });
}, before, after, origin); /* augur-inject:contract-end:32bb2b73 */ }
}
