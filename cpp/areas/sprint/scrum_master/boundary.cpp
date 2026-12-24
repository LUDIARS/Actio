// Domain: sprint-human-gates
#include "boundary.hpp"
#include "actio/area.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:d8105104 */
#include "../contracts/phase_write_contract.hpp" /* augur-inject:contract-predicate:a4d3850d */

namespace actio::sprint {
bool isPhaseWrite(std::string_view method, std::string_view path) { return ::augur::invoke_observed(::augur::ContractSpec{"C-230", "64568b2e", "areas/sprint/scrum_master/boundary.cpp:6"}, actio::contracts::phase_write, [&]() -> bool { /* augur-inject:contract-wrap:64568b2e */
    auto rest = path;  // the contract reads the path after this
    const auto literal = [&](std::string_view text) {
        if (!rest.starts_with(text)) return false;
        rest.remove_prefix(text.size());
        return true;
    };
    // One non-empty segment, up to but not including the next slash.
    const auto segment = [&] {
        const auto end = rest.find('/');
        if (end == 0 || end == std::string_view::npos) return false;
        rest.remove_prefix(end);
        return true;
    };
    if (!literal("/api/teams/") || !segment() || !literal("/planning/sprints/") || !segment() || !literal("/phase/"))
        return false;
    return (method == "PUT" && rest == "context") || (method == "POST" && rest == "decisions");
}, method, path); /* augur-inject:contract-end:64568b2e */ }

portus::Reply scrumMasterBoundary(portus::RequestContext& request, const portus::Next& next) {
    const auto& method = request.method;
    const bool reads = method == "GET" || method == "HEAD" || method == "OPTIONS";
    if (request.headers.find(scrumMasterHeader) && !reads && request.path.starts_with("/api/")
        && !isPhaseWrite(method, request.path))
        return privateJson(portus::Json::object({
            {"error", "スクラムマスター役はスプリントのフェーズ操作だけを実行できます"}}), 403);
    return next();
}
}
