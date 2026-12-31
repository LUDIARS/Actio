// Domain: identity-access
#include "actio/access/guards.hpp"
#include "actio/access/task_view.hpp"
#include <algorithm>
#include "all_rows.hpp"
#include "api_client_auth.hpp"
#include "team_role.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:f57b1f19 */
#include "contracts/human_team_role_contract.hpp" /* augur-inject:contract-predicate:be3c300a */
#include "contracts/can_view_task_contract.hpp" /* augur-inject:contract-predicate:529460d4 */

namespace actio::access {
ApiClient requireApiClient(HttpCall& call, std::string_view scope) {
    const auto credentials = readApiCredentials(call.request.headers);
    if (!credentials) throw HttpReject(401, missingCredentialsBody());
    try {
        auto client = authenticateApiClientRow(call.db(), call.deadline, *credentials, scope);
        return {std::move(client.id), std::move(client.userId)};
    } catch (const ApiAuthError& rejected) {
        throw HttpReject(rejected.status, rejected.body);
    }
}

std::string humanTeamRole(std::string_view user, std::string_view role) { return ::augur::invoke_observed(::augur::ContractSpec{"C-100", "45774a69", "areas/access/guards.cpp:21"}, actio::contracts::human_team_role, [&]() -> std::string { /* augur-inject:contract-wrap:45774a69 */
    return isAiMember(user) || isServiceId(user) || role == "ai" ? std::string() : std::string(role);
}, user, role); /* augur-inject:contract-end:45774a69 */ }

std::string requireDecidedBy(HttpCall& call, std::string_view team, bool leader) {
    auto decider = call.request.headers.get("x-decided-by");
    if (decider.empty()) throw HttpReject(403, "X-Decided-By (Actio user id) is required for service requests");
    std::string role;
    if (!decider.contains('\0')) {
        const auto rows = call.db().query({"SELECT role FROM team_members WHERE team_id = $1 AND user_id = $2",
                                           {team, decider}, 1}, call.deadline);
        if (!rows.empty()) role = humanTeamRole(decider, rows.front().at(0).value_or(""));
    }
    if (role != "leader" && (leader || role != "member"))
        throw HttpReject(403, "decided_by user does not hold the required team role");
    call.teamRole = role;
    return decider;
}

bool loopbackOrAdmin(const Call& call) {
    return call.principal.access == Access::Loopback || call.principal.role == "admin";
}

bool localOwnerOrAdmin(const Call& call) { return call.principal.localOwner() || call.principal.role == "admin"; }

bool humanLogin(const Call& call) {
    const auto& user = call.principal;
    return user.access == Access::Token && user.id != "anonymous" && user.id != "actio-local" && !isAiMember(user.id);
}

TaskViewer resolveTaskViewer(Call& call) {
    TaskViewer viewer{localOwnerOrAdmin(call), call.principal.id, {}};
    if (viewer.unrestricted) return viewer;
    const auto rows = readAllRows(call.db(), call.deadline, "SELECT team_id FROM team_members WHERE user_id = $1",
                                  {viewer.userId}, shortRows);
    for (const auto& row : rows) viewer.teamIds.push_back(row.at(0).value());
    return viewer;
}

bool canViewTask(const TaskViewer& viewer, std::string_view owner, const std::optional<std::string>& assignee,
                 const std::optional<std::string>& team) { return ::augur::invoke_observed(::augur::ContractSpec{"C-101", "6b33c5ca", "areas/access/guards.cpp:60"}, actio::contracts::can_view_task, [&]() -> bool { /* augur-inject:contract-wrap:6b33c5ca */
    return viewer.unrestricted || owner == viewer.userId || assignee == viewer.userId
        || (team && std::ranges::find(viewer.teamIds, *team) != viewer.teamIds.end());
}, viewer, owner, assignee, team); /* augur-inject:contract-end:6b33c5ca */ }
}
