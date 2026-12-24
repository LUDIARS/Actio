// Domain: administration
#pragma once
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include "augur/contract_runtime.hpp"

namespace actio::platform { bool isLocalSetting(std::string_view key); }

namespace actio::contracts {
// Between 1 and 64 distinct names, and never a deployment setting that belongs to this machine.
inline const auto parse_secret_keys_contract = augur::post_only(
    [](const std::vector<std::string>& keys, std::string_view) {
        if (keys.empty() || keys.size() > 64 || std::set<std::string>(keys.begin(), keys.end()).size() != keys.size()) return false;
        for (const auto& key : keys) {
            if (key.empty() || platform::isLocalSetting(key)) return false;
        }
        return true;
    });
}
