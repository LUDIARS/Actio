// Domain: chat-integration
// Who may use the chat routes, in Node's order of checks, and what a failure reveals.
#include "discord_commands.hpp"
#include "fixture.hpp"

namespace {
using namespace actio;
using namespace actio::chat;
using chat::test::require;
using portus::Json;

struct Site {
    chat::test::Fixture fixture;
    portus::Router router;
    Site() : router(actio::assembleApp("test", fixture.services).options.routes) {
        // The access area installs its own Identity while the application is put together.
        fixture.services->identity = fixture.identity;
    }

    portus::Reply send(const char* method, const std::string& path, const std::string& body = "", const std::string& authorization = "") {
        const auto match = router.match(method, path);
        require(match.has_value(), "route missing: " + path);
        portus::RequestContext request;
        request.method = method;
        request.path = path;
        request.target = path;
        request.params = match->params;
        request.body = body;
        if (!authorization.empty()) request.headers.add("authorization", authorization);
        return match->def->handler(request);
    }
    void expect(const char* method, const std::string& path, const std::string& body, int status, const std::string& text) {
        const auto reply = send(method, path, body);
        require(reply.status == status && reply.body.contains(text), std::string(method) + ' ' + path + " answered "
            + std::to_string(reply.status) + ' ' + reply.body);
    }
    void actAs(std::string id, Access access, std::string role = "general") {
        fixture.identity->principal = {std::move(id), "", "", std::move(role), access};
    }
};

const std::vector<std::pair<const char*, const char*>> writes{{"POST", "commands"}, {"PUT", "connection"}, {"PUT", "destination"},
    {"PUT", "discussion/200000"}, {"POST", "intakes/i/confirm"}, {"POST", "outbox/o/retry"}};
const std::string base = "/api/teams/team/chat/";

void checkRoles() {
    Site site;
    auto& members = site.fixture.pool->tables.members;
    for (const auto& [id, access] : {std::pair("anonymous", Access::Anonymous), std::pair("actio-local", Access::Token)}) {
        site.actAs(id, access);
        for (const char* path : {"/api/teams/chat/local-team", "/api/teams/chat/local-project"})
            site.expect("POST", path, "{", 403, "人間のログインが必要です");
        site.expect("GET", base + "state", "", 403, "Forbidden");
    }
    site.actAs("member", Access::Token);
    site.expect("GET", base + "state", "", 403, "Forbidden");
    members[{"team", "member"}] = "member";
    site.expect("GET", base + "state", "", 200, "\"canManage\":false");
    for (const auto& [method, path] : writes) site.expect(method, base + path, "{", 403, "Forbidden");
    members[{"team", "actio-local"}] = "leader";
    site.actAs("actio-local", Access::Token);
    for (const auto& [method, path] : writes) site.expect(method, base + path, "{", 403, "人間のログインで操作してください");

    // A leader manages the team, but not credentials or destinations.
    members[{"team", "member"}] = "leader";
    site.actAs("member", Access::Token);
    site.expect("GET", base + "state", "", 200, "\"canManage\":true");
    for (const auto& [method, path] : writes) {
        const bool administrator = std::string_view(path) == "commands" || std::string_view(path) == "destination";
        site.expect(method, base + path, "{", administrator ? 403 : 400, administrator ? "管理者" : "入力内容を確認してください");
    }
    const std::string first = R"({"revision":0,"connection":{"platform":"discord","workspaceId":"100000","backlogChannelId":"200000"}})";
    site.expect("PUT", base + "connection", first, 403, "初回接続");
    for (const auto& [access, role] : {std::pair(Access::Loopback, "general"), std::pair(Access::CfAccess, "general"), std::pair(Access::Token, "admin")}) {
        Site fresh;
        fresh.actAs(access == Access::Token ? "root" : "actio-local", access, role);
        fresh.expect("PUT", base + "connection", first, 200, "\"revision\":1");
    }
    site.actAs("actio-local", Access::Loopback);
    site.expect("PUT", base + "connection", first, 200, "\"revision\":1");
    site.actAs("member", Access::Token);
    site.expect("PUT", base + "connection", R"({"revision":1,"connection":{"platform":"discord","workspaceId":"100000","backlogChannelId":"200000","dailyAt":"08:00"}})", 200, "08:00");
    site.expect("PUT", base + "connection", R"({"revision":2,"connection":{"platform":"discord","workspaceId":"100000","backlogChannelId":"200000","tokenRef":"ACTIO_DISCORD_OTHER"}})", 403, "管理者");
}

void checkDestination() {
    Site site;
    auto& pool = *site.fixture.pool;
    const auto stopped = chat::test::connection({{"enabled", false}});
    pool.put("team", "connection", "discord", stopped);
    site.fixture.settings = {{"ACTIO_CHAT_MODE", "discord"}, {"ACTIO_DISCORD_MAIN", "fixture-token"}};
    site.fixture.services->fetch = [&](const std::string& url, const portus::FetchRequest&) {
        require(pool.open == 0, "a database lease was held during HTTP");
        portus::FetchResponse response;
        response.status = 200;
        response.body = url.ends_with("@me") ? R"({"id":"5"})" : R"({"guild_id":"100000","type":0})";
        return response;
    };
    const std::string move = R"({"revision":1,"connection":{"platform":"discord","workspaceId":"100000","backlogChannelId":"200002","tokenRef":"ACTIO_DISCORD_MAIN"}})";
    pool.tables.lease = {{"worker", "9999-01-01T00:00:00.000Z"}};
    site.expect("PUT", base + "destination", move, 409, "配送処理中です");
    pool.tables.lease.clear();
    for (const char* kind : {"intake", "surface", "outbox"}) {
        pool.put("team", kind, "pending", Json::object(), "unknown");
        site.expect("PUT", base + "destination", move, 409, "投稿先を変更できません");
        require(pool.tables.lease.empty(), "lease kept after a refusal");
        pool.tables.records.erase({"team", kind, "pending"});
    }
    pool.dropDuring = "WHERE kind='connection'";
    site.expect("PUT", base + "destination", move, 503, "");
    require(pool.tables.lease.empty(), "lease kept after the database connection was lost");
    pool.put("team", "message", "old", Json::object({{"content", "retained"}}));
    site.expect("PUT", base + "destination", move, 200, "200002");
    require(pool.all("team", "connection-history").size() == 1 && !pool.record("team", "message", "old").is_null(), "history lost");
    pool.put("team", "connection", "discord", with(stopped, {{"enabled", true}}));
    site.expect("PUT", base + "destination", move, 409, "先に停止してください");
}

void checkFailures() {
    Site site;
    auto& pool = *site.fixture.pool;
    pool.put("team", "health", "discord", Json::object({{"error", "x"}, {"visibilityBlocked", true}}));
    pool.put("team", "channel", "200000", Json::object({{"id", "200000"}}));
    pool.put("team", "intake", "i", Json::object({{"id", "i"}, {"content", "private"}}));
    site.expect("GET", base + "logs/200000", "", 403, "閲覧権限");
    const auto state = site.send("GET", base + "state");
    require(state.status == 200 && !state.body.contains("private") && state.body.contains(R"("channels":[])"), "blocked team still shows its log");
    site.fixture.settings["ACTIO_CHAT_MODE"] = "other";
    site.expect("GET", base + "state", "", 503, "ACTIO_CHAT_MODE");
    site.fixture.settings.clear();
    pool.put("team", "outbox", "o", Json("not an object"), "unknown");
    pool.tables.records[{"team", "health", "discord"}].body = "{";
    site.expect("GET", base + "logs/200000", "", 503, "チャット処理を完了できませんでした");
}

// Node's body limit ends in the same 503 as any other failure. The server applies it before it reads the body.
void checkBodyLimits() {
    Site site;
    std::size_t found = 0;
    for (const auto& route : site.router.list()) {
        const bool command = route.path.starts_with("/api/chat/commands/");
        if (!command && !(route.path.starts_with("/api/") && route.path.contains("/chat/"))) continue;
        ++found;
        const auto reply = route.body_too_large(portus::RequestHead{});
        require(route.max_body_bytes == (command ? 64'000u : 160'000u) && reply.status == 503
            && reply.body.contains(command ? "command_unavailable" : "チャット処理を完了できませんでした"), "body limit differs: " + route.path);
    }
    require(found == 12, "a chat route has no limit");
}

void checkCommandRoutes() {
    Site site;
    site.fixture.identity->principal = {};
    site.fixture.settings = {{"ACTIO_CHAT_MODE", "concordia"}, {"ACTIO_CHAT_SHARED_SECRET", "shared"}};
    const std::string access = "/api/chat/commands/access", body = R"({"guildId":"100000","channelId":"200000"})";
    require(site.send("POST", access, body, "Bearer shared").body == R"({"allowed":false})", "unknown channel admitted");
    site.fixture.pool->put("team", "connection", "discord", chat::test::connection());
    require(site.send("POST", access, body, "Bearer shared").body == R"({"allowed":true})", "configured channel refused");
    site.fixture.pool->put("other", "connection", "discord", chat::test::connection({{"teamId", "other"}}));
    require(site.send("POST", access, body, "Bearer shared").body == R"({"allowed":false})", "ambiguous channel admitted");
    for (const char* wrong : {"", "Bearer ", "Bearer sharee", "Bearer shared ", "shared"})
        require(site.send("POST", access, body, wrong).status == 401, "wrong secret admitted");
    site.fixture.settings.erase("ACTIO_CHAT_SHARED_SECRET");
    require(site.send("POST", access, body, "Bearer ").status == 401, "empty secret admitted");
    site.fixture.pool->broken = true;
    site.fixture.settings = {{"ACTIO_CHAT_MODE", "discord"}};
    const auto failed = site.send("POST", "/api/chat/commands/discord/team/interactions", "{}");
    require(failed.status == 503 && failed.body == R"({"error":"command_unavailable"})", "failure answered differently");
}

// Registration talks to Discord with the Bot token, which never shows up in an answer or a stored row.
void checkRegistration() {
    Site site;
    site.fixture.pool->put("team", "connection", "discord", chat::test::connection({{"tokenRef", "ACTIO_DISCORD_MAIN"}}));
    site.fixture.settings = {{"ACTIO_CHAT_MODE", "discord"}, {"ACTIO_DISCORD_MAIN", "fixture-token"}, {"ACTIO_DISCORD_MAIN_PUBLIC_KEY", "fixture-key"}};
    std::string endpoint;
    std::vector<Json> registered;
    site.fixture.services->fetch = [&](const std::string& url, const portus::FetchRequest& request) {
        portus::FetchResponse response;
        response.status = 200;
        if (request.method == "POST") {
            require(url == "https://discord.com/api/v10/applications/77/guilds/100000/commands", "registered elsewhere: " + url);
            registered.push_back(Json::parse(request.body));
        }
        response.body = Json::object({{"id", "77"}, {"interactions_endpoint_url", endpoint.empty() ? Json() : Json(endpoint)}}).dump();
        return response;
    };
    const std::string path = "/api/chat/commands/discord/team/interactions";
    for (const auto& wrong : std::vector<std::string>{"", "http://actio.example" + path, "https://actio.example/api/chat/commands/discord/other/interactions"}) {
        endpoint = wrong;
        site.expect("POST", base + "commands", "", 400, "Interactions Endpoint");
    }
    require(registered.empty(), "registered for a wrong endpoint");
    endpoint = "https://actio.example" + path + "?a=1";
    site.expect("POST", base + "commands", "", 200, path);
    require(Json(registered) == backlogCommands(), "commands differ");
    const auto state = site.send("GET", base + "state").body;
    require(state.contains("ACTIO_DISCORD_MAIN") && !state.contains("fixture-"), "a secret left the settings");
}
}

int main() {
    return chat::test::runTests([] {
        checkRoles();
        checkDestination();
        checkFailures();
        checkBodyLimits();
        checkCommandRoutes();
        checkRegistration();
    });
}
