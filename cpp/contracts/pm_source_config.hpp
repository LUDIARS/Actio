// Domain: project-management
#pragma once
#include <algorithm>
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto pm_source_config = augur::post_only(
    [](const portus::Json& result, std::string_view, const portus::Json& input,
       const portus::Json& previous, std::string_view) {
        const auto& token = result.at("token").as_string();
        const auto& retained = previous.at("token").as_string();
        if (!input.find("token") && retained.starts_with("enc:v1:")) return token == retained;
        return token.starts_with("enc:v1:") && std::ranges::count(token, ':') == 5
            && token != input.at("token").as_string() && token != retained;
    });
}
