// Domain: sprint-human-gates
#include "admins.hpp"
#include <algorithm>
#include "planning_unicode.hpp"
#include "portus/util.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:624a91b2 */
#include "../contracts/cc_admins_contract.hpp" /* augur-inject:contract-predicate:4239a9fe */

namespace actio::sprint {
std::map<std::string, std::string> parseCcAdmins(std::string_view setting) { return ::augur::invoke_observed(::augur::ContractSpec{"C-234", "25f3e2a0", "areas/sprint/dialogue/admins.cpp:8"}, actio::contracts::cc_admins, [&]() -> std::map<std::string, std::string> { /* augur-inject:contract-wrap:25f3e2a0 */
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    const auto word = [&](char c) { return digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-'; };
    std::map<std::string, std::string> admins;
    const auto value = trimPlanningInput(setting);
    if (value.empty()) return admins;
    for (const auto& entry : portus::split(value, ',')) {
        auto parts = portus::split(entry, ':');
        if (parts.size() != 2) return {};
        const auto alias = trimPlanningInput(parts[0]);
        const auto id = trimPlanningInput(parts[1]);
        if (alias.empty() || alias.size() > 32 || !std::ranges::all_of(alias, word)
            || id.size() < 17 || id.size() > 20 || !std::ranges::all_of(id, digit) || !admins.emplace(id, alias).second)
            return {};
    }
    return admins;
}, setting); /* augur-inject:contract-end:25f3e2a0 */ }
}
