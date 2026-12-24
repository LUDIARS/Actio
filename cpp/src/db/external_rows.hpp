// Domain: external-modules
#pragma once
#include <optional>
#include <string>
#include <vector>
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
// Bind owned SQL text, mapping nullopt to SQL NULL.
inline std::vector<portus::DbText> bindText(const std::vector<std::optional<std::string>>& values) {
    std::vector<portus::DbText> params;
    params.reserve(values.size());
    for (const auto& value : values) params.push_back(value ? portus::DbText(*value) : std::nullopt);
    return params;
}

// Parse rows whose first column is one json_build_object projection into a JSON array.
inline portus::Json parseRows(const std::vector<portus::DbRow>& rows) {
    auto items = portus::Json::array();
    for (const auto& row : rows) {
        if (row.at(0)) items.push_back(portus::Json::parse(*row.at(0)));
    }
    return items;
}
}
