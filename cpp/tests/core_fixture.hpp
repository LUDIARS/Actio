// Domain: service-runtime
#pragma once
// The core routes over a test's pool, as the server registers them.
#include "actio/core_routes.hpp"

namespace core_routes {
inline std::shared_ptr<actio::Services> add(portus::HttpServerOptions& options, bool localMode, std::shared_ptr<portus::DbPool> pool,
                                            std::shared_ptr<actio::IssueFields> fields = {},
                                            std::shared_ptr<actio::CommentEvents> comments = {}) {
    auto services = actio::makeServices(localMode, std::move(pool));
    if (fields) services->fields = std::move(fields);
    if (comments) services->comments = std::move(comments);
    actio::Area area(services);
    actio::addCoreRoutes(area);
    for (auto& route : area.routes) options.routes.push_back(std::move(route));
    return services;
}
}
