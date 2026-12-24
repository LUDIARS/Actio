// Domain: task-modules
#pragma once
#include <string_view>
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
inline const auto task_page_order = augur::post_only(
    [](bool matches, std::string_view, std::string_view) {
        return matches;
    });
}
