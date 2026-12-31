// Domain: service-link
#include "desk.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include "actio/area.hpp"
#include "portus/cbor.hpp"
#include "portus/id.hpp"
#include "portus/util.hpp"

namespace actio::wire {
namespace {
using portus::Json;

struct Invalid : std::runtime_error {
    using runtime_error::runtime_error;
};

// CBOR here carries whole numbers up to 2^53 only (AIFormat service-transport.md). Another number, which only a plugin's own
// data holds, goes as its decimal text.
Json carried(const Json& value) {
    if (value.is_number()) {
        constexpr double limit = 9007199254740991.0;
        const auto number = value.as_number();
        return number == std::trunc(number) && std::abs(number) <= limit ? value : Json(value.dump());
    }
    if (value.is_array()) {
        auto out = Json::array();
        for (const auto& item : value.items()) out.push_back(carried(item));
        return out;
    }
    if (value.is_object()) {
        auto out = Json::object();
        for (const auto& [key, item] : value.members()) out.set(key, carried(item));
        return out;
    }
    return value;
}

std::string textOf(const Json& value, std::string_view name) {
    if (value.is_string()) return value.as_string();
    if (value.is_number()) return value.dump();
    throw Invalid(std::string(name) + " must be a string");
}

// The request as a process on this PC would send it. Actio serves such a process as the PC's owner in local mode and as
// nobody otherwise.
portus::RequestContext requestFor(const Operation& operation, const Json& params) {
    for (const auto& [key, value] : params.members())
        if (std::ranges::find(operation.params, key, &Param::name) == operation.params.end()) throw Invalid("unknown key: " + key);
    portus::RequestContext request;
    request.method = operation.method;
    request.path = operation.path;
    auto fields = Json::object();
    for (const auto& [name, place] : operation.params) {
        const std::string key(name);
        const auto* value = params.find(key);
        if (!value) {
            if (place == Place::Query) continue;
            throw Invalid(key + " is required");
        }
        if (place == Place::Body) {
            if (!value->is_object()) throw Invalid(key + " must be a map");
            request.body = value->dump();
        } else if (place == Place::Field) {
            fields.set(key, *value);
        } else if (place == Place::Query) {
            const auto text = textOf(*value, name);
            request.query.set(key, text);
            request.raw_query += (request.raw_query.empty() ? "" : "&") + key + '=' + portus::percent_encode_component(text);
        } else {
            const auto text = value->is_string() ? value->as_string() : std::string();
            if (text.empty()) throw Invalid(key + " must be a string that is not empty");
            request.params.set(key, text);
            request.query.set(key, text);
            const auto slot = '{' + key + '}';
            request.path.replace(request.path.find(slot), slot.size(), portus::percent_encode_component(text));
        }
    }
    if (!fields.members().empty()) request.body = fields.dump();
    request.target = request.path + (request.raw_query.empty() ? "" : "?" + request.raw_query);
    request.req_id = portus::uuidv4();
    request.remote_addr = "127.0.0.1";
    request.headers.add("Host", "localhost");
    if (!request.body.empty()) request.headers.add("Content-Type", "application/json");
    return request;
}

std::string reasonIn(const portus::Reply& reply) {
    try {
        const auto body = Json::parse(reply.body);
        if (body.at("error").is_string()) return body.at("error").as_string();
    } catch (const portus::JsonError&) {
        // Some answers are plain text.
    }
    return "request refused";
}

Refused refusalFor(const portus::Reply& reply) {
    auto reason = reasonIn(reply);
    switch (reply.status) {
    case 401:
    case 403: return {Failure::Forbidden, false, std::move(reason)};
    case 404: return {Failure::NotFound, false, std::move(reason)};
    case 409:
    case 410: return {Failure::Conflict, false, std::move(reason)};
    case 413: return {Failure::TooLarge, false, std::move(reason)};
    case 502:
    case 503:
    case 504: return {Failure::Unavailable, true, std::move(reason)};
    default: break;
    }
    if (reply.status >= 400 && reply.status < 500) return {Failure::InvalidArgument, false, std::move(reason)};
    return {Failure::Unavailable, false, "internal error"};
}
}

Desk::Desk(const portus::HttpServerOptions& options, Setting setting)
    : setting_(std::move(setting)), middlewares_(options.middlewares) {
    for (const auto& operation : operations()) {
        const auto found = std::ranges::find_if(options.routes, [&](const portus::RouteDef& route) {
            return route.method == operation.method && route.path == operation.path;
        });
        if (found == options.routes.end()) throw std::logic_error("no route does " + std::string(operation.name));
        routes_.emplace(operation.number, std::make_shared<const portus::RouteDef>(*found));
    }
}

portus::Reply Desk::run(portus::RequestContext& request, std::size_t index) const {
    if (index == middlewares_.size()) return request.route->handler(request);
    return middlewares_[index](request, [&] { return run(request, index + 1); });
}

Answer Desk::answer(const Operation& operation, const Json& params, const std::string& caller) const {
    portus::RequestContext request;
    try {
        request = requestFor(operation, params);
    } catch (const Invalid& invalid) {
        return {{}, Refused{Failure::InvalidArgument, false, invalid.what()}};
    }
    request.route = routes_.at(operation.number);
    if (operation.scope == readTasks) request.state.set(service_caller_state, caller);
    if (!operation.secret.empty())
        request.headers.add("Authorization", "Bearer " + setting_(std::string(operation.secret)));
    const auto reply = run(request, 0);
    if (reply.status < 200 || reply.status >= 300) return {{}, refusalFor(reply)};
    auto body = carried(Json::parse(reply.body));
    if (operation.tellsCreated) body.set("created", reply.status == 201);
    auto encoded = portus::cbor_encode(body);
    if (encoded.bytes) return {std::move(*encoded.bytes), {}};
    return {{}, Refused{Failure::TooLarge, false, "the answer does not fit into one message; ask for less"}};
}
}
