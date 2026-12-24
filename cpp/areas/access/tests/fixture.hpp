// Domain: identity-access
#pragma once
#include <map>
#include <stdexcept>
#include "actio/access/cernere.hpp"
#include "actio/app.hpp"

inline void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

// The assembled application with settings, a recorded network and no database unless the test gives one.
struct AppFixture {
    std::map<std::string, std::string> settings;
    std::map<std::string, std::string> posted;  // address to body of every outbound request
    std::function<portus::FetchResponse(const std::string&)> respond;
    std::shared_ptr<actio::Services> services;
    actio::App app;

    AppFixture() = default;
    AppFixture(const AppFixture&) = delete;
    AppFixture& operator=(const AppFixture&) = delete;

    // Deferred work may still call into this fixture and the test's locals.
    ~AppFixture() {
        if (services) services->finish();
    }

    void start(bool localMode, std::shared_ptr<portus::DbPool> pool = {}, bool real = false) {
        services = actio::makeServices(localMode, std::move(pool));
        services->setting = [this](const std::string& key) {
            const auto found = settings.find(key);
            return found == settings.end() ? std::string() : found->second;
        };
        services->fetch = [this](const std::string& url, const portus::FetchRequest& request) {
            posted[url] = request.body;
            if (!respond) throw portus::FetchError("unreachable");
            return respond(url);
        };
        if (real) services->openPool = [](std::string) { return std::shared_ptr<portus::DbPool>(); };
        app = actio::assembleApp("test", services);
    }
};

inline portus::RequestContext makeRequest(const char* method, const std::string& target, const char* peer, const char* host,
                                          const portus::HeaderList& headers = {}, std::string body = {}) {
    portus::RequestContext request;
    request.method = method;
    request.target = target;
    request.path = target.substr(0, target.find('?'));
    request.body = std::move(body);
    request.remote_addr = peer;
    request.headers.add("Host", host);
    for (const auto& [name, value] : headers) request.headers.add(name, value);
    return request;
}

inline portus::Reply send(const actio::App& app, portus::RequestContext request) {
    const portus::Router router(app.options.routes);
    const auto match = router.match(request.method, request.target);
    require(match.has_value(), "route missing");
    request.params = match->params;
    return match->def->handler(request);
}

inline std::string header(const portus::Reply& reply, std::string_view name) {
    for (const auto& [key, value] : reply.headers)
        if (key == name) return value;
    return {};
}
