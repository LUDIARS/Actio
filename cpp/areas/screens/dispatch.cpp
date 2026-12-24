// Domain: web-frontend
#include "dispatch.hpp"
#include "portus/util.hpp"

namespace actio::screens {
std::shared_ptr<Dispatch> Dispatch::attach(Area& area) {
    auto dispatch = std::make_shared<Dispatch>();
    area.configure([dispatch](portus::HttpServerOptions& options) {
        // Only the API. A screen's own route holds this object, so a copy of it here would keep both alive for ever.
        std::vector<portus::RouteDef> api;
        for (const auto& route : options.routes) if (route.path.starts_with("/api/")) api.push_back(route);
        dispatch->router_.emplace(std::move(api), options.routing);
        dispatch->middlewares_ = options.middlewares;
        dispatch->usual_limit_ = options.max_body_bytes;
    });
    return dispatch;
}

portus::Reply Dispatch::call(const portus::RequestContext& outer, const std::string& method, const std::string& target,
                             const portus::Json* body) const {
    auto match = router_.value().match(method, target);
    if (!match) return portus::json(portus::Json::object({{"error", "Not Found"}}), 404);
    auto sent = body ? body->dump() : std::string();
    if (sent.size() > match->def->max_body_bytes.value_or(usual_limit_))
        return portus::json(portus::Json::object({{"error", "内容が大きすぎるため送れません。減らしてからもう一度送ってください"}}), 413);
    portus::RequestContext inner = outer;
    inner.method = method;
    inner.target = target;
    inner.path = target.substr(0, target.find('?'));
    inner.route = match->def;
    inner.params = std::move(match->params);
    inner.query = std::move(match->query);
    inner.raw_query = std::move(match->raw_query);
    inner.state = portus::Json::object();
    inner.body = std::move(sent);
    inner.headers = {};
    for (const auto& [name, value] : outer.headers.all()) {
        const auto lower = portus::to_lower(name);
        if (!lower.starts_with("content-") && lower != "transfer-encoding") inner.headers.add(name, value);
    }
    if (body) {
        inner.headers.add("content-type", "application/json");
        if (match->def->should_merge_body) portus::merge_body(inner.query, inner.body, inner.params);
    }
    for (const auto& [name, value] : inner.params.members()) inner.query.set(name, value);

    std::size_t depth = 0;
    portus::Next next = [&]() -> portus::Reply {
        if (depth == middlewares_.size()) return match->def->handler(inner);
        const auto& middleware = middlewares_[depth++];
        return middleware(inner, next);
    };
    return next();
}
}
