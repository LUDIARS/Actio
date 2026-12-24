// Domain: web-frontend
// /login says only what is known here, and /logout signs out this browser for a form of this site alone.
#include <cstdio>
#include <exception>
#include "../../platform/tests/harness.hpp"

namespace actio { void register_screens(Area& area); }

namespace {
using namespace platform_test;
int logouts = 0;

void addApi(actio::Area& area) {
    area.route("POST", "/api/auth/logout", actio::Guard::open(), [](actio::HttpCall&) {
        ++logouts;
        auto reply = portus::json(Json::object({{"ok", true}}));
        reply.headers.emplace_back("Set-Cookie", "actio_token=; Max-Age=0; Path=/");
        return reply;
    });
}

Client client(actio::Principal reader) {
    auto made = services(true, {});
    const auto identity = std::make_shared<FixedIdentity>();
    identity->principal = std::move(reader);
    made->identity = identity;
    return Client(actio::assembleApp("test", made, {{"screens", actio::register_screens}, {"zz_api", addApi}}));
}

portus::Reply logOut(const Client& screens, std::vector<std::pair<std::string, std::string>> headers) {
    headers.emplace_back("Content-Type", "application/x-www-form-urlencoded");
    return screens.send({.method = "POST", .target = "/logout", .headers = std::move(headers)});
}
}

int main() try {
    const auto stranger = client({});
    const auto page = stranger.get("/login");
    require(page.status == 200 && header(page, "cache-control") == "no-store" && page.body.contains("<title>ログイン - Actio</title>")
        && page.body.contains(R"(<a class="button primary" href="/login/start">パスキーで続ける</a>)") && page.body.contains("theme-switch"), "the page did not open");
    require(!page.body.contains("role=\"alert\"") && !page.body.contains("sidebar") && !page.body.contains("<form"), "the page shows more than the button");
    std::vector<std::string> told;
    for (const auto* reason : {"expired", "refused", "unavailable", "settings", "error"}) {
        const auto failed = stranger.get(std::string("/login?failed=") + reason);
        require(failed.status == 200 && failed.body.contains("role=\"alert\"") && failed.body.contains("/login/start"), "a failure is not explained");
        for (const auto& other : told) require(other != failed.body, "two failures read the same");
        told.push_back(failed.body);
    }
    require(stranger.get("/login?failed=%3Cb%3Eattack&code=SECRET-CODE").body == page.body, "the address wrote into the page");

    const auto reader = client({"u1", "山田", "", "general", actio::Access::Token});
    const auto inside = reader.get("/login");
    require(inside.status == 303 && header(inside, "location") == "/", "a signed-in reader saw the login");
    bool refused = false;
    try {
        refused = logOut(reader, {{"Sec-Fetch-Site", "cross-site"}}).status == 403;
    } catch (const actio::HttpReject& reject) {
        refused = reject.status == 403;
    }
    require(refused && logouts == 0, "another site signed the reader out");
    const auto out = logOut(reader, {{"Sec-Fetch-Site", "same-origin"}, {"Cookie", "actio_token=x"}});
    require(out.status == 303 && header(out, "location") == "/login" && header(out, "set-cookie") == "actio_token=; Max-Age=0; Path=/" && logouts == 1, "the logout differs");
    require(header(logOut(stranger, {{"Sec-Fetch-Site", "same-origin"}}), "location") == "/login" && logouts == 1, "a stranger's logout differs");
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
