// Domain: planning-support
#include "executor.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:ea8e0c85 */
#include "../contracts/align_executor_contract.hpp" /* augur-inject:contract-predicate:14b6538e */

namespace actio::plansupport {
namespace {
std::string_view callName(std::string_view id) { return id.starts_with("ai:") ? id.substr(3) : std::string_view(); }
}

Executor alignExecutor(std::string_view assignee, std::string_view previousAssignee, const Executor& current) { return ::augur::invoke_observed(::augur::ContractSpec{"C-216", "9403d0e0", "areas/plansupport/store/executor.cpp:9"}, actio::contracts::align_executor, [&]() -> Executor { /* augur-inject:contract-wrap:9403d0e0 */
    if (const auto name = callName(assignee); !name.empty()) return {"ai", std::string(name)};
    const auto previous = callName(previousAssignee);
    if (!previous.empty() && current.type == "ai" && current.ai == previous) return {};
    return current;
}, assignee, previousAssignee, current); /* augur-inject:contract-end:9403d0e0 */ }
}
