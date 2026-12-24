// Domain: external-modules
#pragma once
#include <string>
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// One numbered line per annotation.
inline const auto revision_annotation_line = augur::post_only(
    [](const std::string& result, const portus::Json&, std::size_t index) {
        return result.starts_with(std::to_string(index + 1) + ". [") && !result.contains('\n');
    });
}
