// Domain: web-frontend
#pragma once
// The screens over a stand-in API that records what they ask for.
#include <cstdio>
#include <exception>
#include <map>
#include "../../platform/tests/harness.hpp"

namespace actio { void register_screens(Area& area); }

namespace screen_test {
using platform_test::Client, platform_test::FixedIdentity, platform_test::header, platform_test::Json, platform_test::Request, platform_test::require,
    platform_test::services, platform_test::Settings;

struct Api {
    // Answers by method and path. Anything else is {} with 200.
    std::map<std::string, std::pair<int, Json>> answers;
    std::vector<std::string> asked;
    Json sent;
};
inline Api api;

inline void addApi(actio::Area& area) {
    area.route("GET", "/", actio::Guard::open(), [](actio::HttpCall&) { return actio::privateJson(Json::object({{"service", "actio"}})); });
    // The rows of the areas that are not assembled here. The middleware below answers them.
    for (const auto& [method, path] : std::initializer_list<std::pair<const char*, const char*>>{
             {"GET", "/api/groups/my"}, {"GET", "/api/groups/{id}"}, {"GET", "/api/profile/me"}, {"PUT", "/api/profile/me"},
             {"GET", "/api/profile/me/roles"}, {"PUT", "/api/profile/me/roles/{groupId}"}, {"GET", "/api/external/docs"},
             {"GET", "/api/external/clients"}, {"POST", "/api/external/clients"}, {"POST", "/api/external/clients/{id}/regenerate"},
             {"PUT", "/api/external/clients/{id}"}, {"DELETE", "/api/external/clients/{id}"}})
        area.route(method, path, actio::Guard::open(), [](actio::HttpCall&) { return portus::json(Json()); });
    // Some of these addresses belong to the older table, so the stand-in answers in front of it.
    area.middleware(900, [](portus::RequestContext& request, const portus::Next& next) {
        if (!request.path.starts_with("/api/")) return next();
        api.asked.push_back(request.method + ' ' + request.target);
        if (!request.body.empty()) api.sent = Json::parse(request.body);
        const auto found = api.answers.find(request.method + ' ' + request.path);
        return found == api.answers.end() ? portus::json(Json::object()) : portus::json(found->second.second, found->second.first);
    });
}

inline Client client(std::string role = "general", actio::Access access = actio::Access::Loopback) {
    auto made = services(true, {});
    const auto identity = std::make_shared<FixedIdentity>();
    identity->principal = {"actio-local", "<i>名前</i>", "me@example.test", std::move(role), access};
    made->identity = identity;
    return Client(actio::assembleApp("test", made, {{"screens", actio::register_screens}, {"zz_api", addApi}}));
}

inline portus::Reply open(const Client& screens, std::string target, std::string parts = {}) {
    Request request{.target = std::move(target), .headers = {{"Accept", "text/html,*/*;q=0.8"}}};
    if (!parts.empty()) request.headers = {{"Accept", "*/*"}, {"X-Actio-Parts", std::move(parts)}};
    return screens.send(request);
}

inline portus::Reply submit(const Client& screens, std::string target, std::string body = {}, std::string site = "same-origin") {
    return screens.send({.method = "POST", .target = std::move(target), .body = std::move(body), .headers = {{"Sec-Fetch-Site", std::move(site)}}});
}

inline bool has(const portus::Reply& reply, std::string_view text) { return reply.body.contains(text); }
inline bool asked(std::string_view what) {
    for (const auto& one : api.asked) if (one == what) return true;
    return false;
}

template<class Test> int run(Test test) {
    try {
        test();
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
}
