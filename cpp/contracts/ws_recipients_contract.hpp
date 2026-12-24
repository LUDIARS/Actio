// Domain: realtime-channel
#pragma once
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
inline const auto ws_recipients_contract = augur::post_only(
    [](const std::vector<std::string>& result, const std::vector<std::string>& members, std::string_view actor) {
        std::set<std::string> expected(members.begin(), members.end());
        expected.erase("");
        expected.erase(std::string(actor));
        return result.size() == expected.size()
            && std::set<std::string>(result.begin(), result.end()) == expected;
    });
}
