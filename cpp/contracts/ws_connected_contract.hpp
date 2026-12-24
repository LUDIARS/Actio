// Domain: realtime-channel
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto ws_connected_contract = augur::post_only(
    [](const portus::Json& result, std::string_view session, const portus::Json& user) {
        const auto& profile = result.at("user");
        return !session.empty() && result.at("type").as_string() == "connected"
            && result.at("session_id").as_string() == session && profile.members().size() == 3
            && !profile.at("id").as_string().empty() && profile.at("id") == user.at("id")
            && profile.at("name") == user.at("name") && profile.at("role") == user.at("role");
    });
}
