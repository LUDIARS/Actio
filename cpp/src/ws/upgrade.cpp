#include "upgrade.hpp"
#include "actio/local_access.hpp"
#include "actio/local_owner.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:3291dafa */
#include "../../contracts/ws_upgrade_contract.hpp" /* augur-inject:contract-predicate:e9afb779 */

namespace actio {
std::optional<portus::Json> authorizeWebSocket(bool localMode, const portus::RequestHead& request,
                                               std::string_view peer) { return ::augur::invoke_observed(::augur::ContractSpec{"C-65", "783bdfdf", "src/ws/upgrade.cpp:6"}, actio::contracts::ws_upgrade_contract, [&]() -> std::optional<portus::Json> { /* augur-inject:contract-wrap:783bdfdf */
    portus::RequestContext context;
    context.path = "/ws";
    context.headers = request.headers;
    context.remote_addr = peer;
    if (!localMode || !allowsLocalOwner(context)) return std::nullopt;
    return localOwnerProfile();
}, localMode, request, peer); /* augur-inject:contract-end:783bdfdf */ }
}
