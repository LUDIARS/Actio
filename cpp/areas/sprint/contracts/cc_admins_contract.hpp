// Domain: sprint-human-gates
#pragma once
#include <algorithm>
#include "augur/contract_runtime.hpp"
#include "../dialogue/admins.hpp"

namespace actio::contracts {
inline const auto cc_admins = augur::post_only(
    [](const std::map<std::string, std::string>& result, std::string_view setting) {
        const auto entries = static_cast<std::size_t>(std::ranges::count(setting, ',')) + 1;
        return result.empty() || (result.size() == entries && std::ranges::all_of(result, [](const auto& admin) {
            return admin.first.size() >= 17 && admin.first.size() <= 20
                && admin.first.find_first_not_of("0123456789") == std::string::npos
                && !admin.second.empty() && admin.second.size() <= 32;
        }));
    });
}
