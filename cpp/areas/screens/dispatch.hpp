// Domain: web-frontend
#pragma once
#include <memory>
#include <optional>
#include <string>
#include "actio/area.hpp"

namespace actio::screens {
// Calls this server's own API without a network round trip. A screen is a client of the API, exactly as the browser
// was: the request passes the same middlewares, guards and validation, so a screen can never do more than its reader.
class Dispatch {
public:
    // The table is complete only after every area registered, so this area's configure() step fills it in.
    static std::shared_ptr<Dispatch> attach(Area& area);
    // Refuses a body over the limit of its route, as the server does. Speaks for the caller of `outer`. `target` is a path with its query. Give back any database lease before.
    portus::Reply call(const portus::RequestContext& outer, const std::string& method, const std::string& target,
                       const portus::Json* body = nullptr) const;

private:
    std::optional<portus::Router> router_;
    std::vector<portus::Middleware> middlewares_;
    std::size_t usual_limit_ = 0;
};
}
