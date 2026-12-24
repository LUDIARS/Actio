// Domain: project-management
#pragma once
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
// "missing" is only claimed with a file list in hand.
inline const auto pm_match_tests = augur::post_only([](const auto& result, const auto& affected, const auto& repository) {
    if (affected.empty()) return result.coverage == "unknown";
    if (!result.files.empty()) return result.coverage == "found";
    return result.coverage == (repository ? "missing" : "unknown");
});
}
