// Domain: administration
#pragma once
// Runs one request through the assembled middlewares and router, as the HTTP server does.
#include <functional>
#include <memory>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#include "actio/app.hpp"
#include "portus/util.hpp"

namespace platform_test {
using portus::Json;
using Settings = std::map<std::string, std::string>;

inline void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct FixedIdentity final : actio::Identity {
    actio::Principal principal;
    actio::Principal resolve(const portus::RequestContext&) override { return principal; }
};

struct RecordedActivity final : actio::ActivityLog {
    std::vector<std::string> lines;
    std::size_t limit = 0;
    void write(std::string_view user, std::string_view name, std::string_view action, std::string_view detail) override {
        lines.push_back(std::string(user) + '|' + std::string(name) + '|' + std::string(action) + '|' + std::string(detail));
    }
    Json recent(std::size_t count) override { limit = count; return Json::array({Json("entry")}); }
};

inline std::shared_ptr<actio::Services> services(bool localMode, Settings values,
                                                 std::shared_ptr<portus::DbPool> pool = {}) {
    auto made = actio::makeServices(localMode, std::move(pool));
    made->setting = [values = std::move(values)](const std::string& key) {
        const auto found = values.find(key);
        return found == values.end() ? std::string() : found->second;
    };
    return made;
}

inline std::string header(const portus::Reply& reply, std::string_view lowerName) {
    for (const auto& [name, value] : reply.headers) {
        if (portus::to_lower(name) == lowerName) return value;
    }
    return {};
}

struct Request {
    std::string method = "GET";
    std::string target = "/";
    std::string body;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string peer = "127.0.0.1";
};

class Client {
public:
    explicit Client(actio::App app) : app_(std::move(app)), router_(app_.options.routes, app_.options.routing) {}

    portus::Reply send(const Request& input) const {
        auto match = router_.match(input.method, input.target);
        if (!match) throw std::runtime_error("no route for " + input.method + ' ' + input.target);
        portus::RequestContext request;
        request.method = input.method;
        request.target = input.target;
        request.path = input.target.substr(0, input.target.find('?'));
        request.remote_addr = input.peer;
        request.route = match->def;
        request.params = match->params;
        request.query = match->query;
        request.raw_query = match->raw_query;
        request.body = input.body;
        request.headers.add("Host", "127.0.0.1:17880");
        for (const auto& [name, value] : input.headers) request.headers.add(name, value);
        // As the server does with accept_request_id.
        const auto given = request.headers.get("x-request-id");
        request.req_id = given.empty() ? "generated" : given;
        return run(request, 0);
    }
    portus::Reply get(std::string target) const { return send({.target = std::move(target)}); }
    const actio::App& app() const { return app_; }

private:
    portus::Reply run(portus::RequestContext& request, std::size_t index) const {
        if (index == app_.options.middlewares.size()) return request.route->handler(request);
        return app_.options.middlewares[index](request, [&] { return run(request, index + 1); });
    }
    actio::App app_;
    portus::Router router_;
};
}
