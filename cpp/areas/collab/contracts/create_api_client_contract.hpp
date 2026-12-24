// Domain: external-modules
#pragma once
#include <algorithm>
#include <string_view>
#include "augur/contract_runtime.hpp"
#include "../session.hpp"

namespace actio::contracts {
// A new key has only the scopes that were asked for, or the three defaults, which leave out "tasks".
inline const auto create_api_client = augur::post_only(
    [](const portus::Json& client, const actio::collab::Session&, std::string_view, const portus::Json& input) {
        const auto& granted = client.at("scopes").items();
        const auto& asked = input.at("scopes").items();
        return client.at("clientId").as_string().starts_with("scl_") && client.at("clientSecret").as_string().size() == 64
            && std::ranges::all_of(granted, [&](const portus::Json& scope) {
                   if (!asked.empty()) return std::ranges::find(asked, scope) != asked.end();
                   return scope == portus::Json("calendar") || scope == portus::Json("reminders")
                       || scope == portus::Json("schedules");
               });
    });
}
