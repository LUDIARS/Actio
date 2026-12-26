// Domain: identity-access
#pragma once
#include <initializer_list>
#include <memory>
#include <utility>
#include "state.hpp"

namespace actio::access {
void addAuthRoutes(Area& area, const std::shared_ptr<AccessState>& state);
void addLoginRoutes(Area& area, const std::shared_ptr<AccessState>& state);
void addUserRoutes(Area& area);
void addProfileRoutes(Area& area);

// Requests that wait for Cernere: at most 8 seconds outside (cernere_client.cpp), and the rest for the database.
inline constexpr RouteOptions cernereRoute{std::chrono::seconds(10), {}};

// Copy members under new names. An absent member stays absent, as JSON.stringify drops undefined.
inline portus::Json pick(const portus::Json& from,
                         std::initializer_list<std::pair<const char*, const char*>> names) {
    auto out = portus::Json::object();
    for (const auto& [to, name] : names)
        if (const auto* value = from.find(name)) out.set(to, *value);
    return out;
}
}
