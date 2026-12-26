// Domain: identity-access
// Signing in, the user lists and profiles, over a fake Cernere and a fake database.
#include <cstdio>
#include "fixture.hpp"
#include "portus/util.hpp"
#include "tokens.hpp"
#include "vectors.hpp"

namespace {
using portus::Json;
namespace access = actio::access;

struct FixturePool final : portus::DbPool {
    std::vector<std::string> statements;
    std::vector<portus::DbRow> users;
    bool member = true;
    bool open = false;

    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(FixturePool& pool) : pool_(pool) {}
        void begin(portus::DbDeadline) override { pool_.open = true; }
        void commit(portus::DbDeadline) override { pool_.open = false; }
        void rollback(portus::DbDeadline) override { pool_.open = false; }

    private:
        FixturePool& pool_;
        void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult& result) override {
            std::string line(query.sql.substr(0, query.sql.find_first_of(" (", 12)));
            for (const auto& param : query.params) line += '|' + std::string(param.value_or("NULL"));
            pool_.statements.push_back(line);
            if (query.sql.contains("FROM users u")) {
                for (const auto& row : pool_.users) result.append({row.at(0), row.at(1)});
            } else if (query.sql.contains("SELECT 1 FROM group_members")) {
                if (pool_.member) result.append({"1"});
            } else if (query.sql.contains("INSERT INTO group_events")) {
                result.append({R"({"id":"event","title":"花見"})"});
            } else if (query.sql.contains("INSERT INTO group_schedules")) {
                result.append({R"({"id":"schedule","title":"朝会"})"});
            } else if (query.sql.contains("FROM user_project_roles") && query.sql.starts_with("SELECT")) {
                result.append({"role-1", "user", "group", "Lead"});
            } else if (!query.sql.starts_with("INSERT INTO users")) {
                require(pool_.open, "role change outside a transaction");
            }
        }
    };
    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override { return std::make_unique<Connection>(*this); }
};

struct Gateway final : access::CernereGateway {
    Json seen;
    bool down = false;
    std::vector<Answer> request(std::string_view, std::string_view action, std::vector<Json> payloads) override {
        std::vector<Answer> answers;
        for (const auto& payload : payloads) {
            seen = payload;
            if (down) answers.push_back({{}, "fetch failed"});
            else answers.push_back({Json::object({{"id", payload.at("userId")}, {"login", "login"}, {"displayName", "Shown"},
                {"email", "mail@example.test"}, {"avatarUrl", nullptr}, {"role", "general"}, {"bio", std::string(action)}}), {}});
        }
        return answers;
    }
};

struct Fixture : AppFixture {
    std::shared_ptr<FixturePool> pool = std::make_shared<FixturePool>();
    std::shared_ptr<Gateway> gateway = std::make_shared<Gateway>();

    explicit Fixture(bool localMode) {
        settings = {{"JWT_SECRET", vectors::hmacKey()}, {"CERNERE_URL", "http://cernere.test"},
                    {"CERNERE_FRONTEND_URL", "https://login.example.test/"}};
        start(localMode, pool);
        services->users = access::makeCernereUsers(gateway);
    }
    portus::Reply call(const char* method, const std::string& target, const char* user = nullptr, std::string body = {},
                       const char* role = "general", portus::HeaderList headers = {}) {
        if (user) headers.emplace_back("Authorization", "Bearer " + access::signServiceToken(
            Json::object({{"sub", user}, {"role", role}}), vectors::hmacKey()));
        return send(app, makeRequest(method, target, "127.0.0.1", "127.0.0.1:17880", headers, std::move(body)));
    }
};

bool answers(const portus::Reply& reply, int status, const char* body) {
    return reply.status == status && Json::parse(reply.body) == Json::parse(body);
}

void checkSignIn() {
    Fixture fixture(false);
    require(answers(fixture.call("GET", "/api/auth/login-url?origin=https%3A%2F%2Factio.example.test"), 200,
        R"({"url":"https://login.example.test/composite/login?origin=https%3A%2F%2Factio.example.test"})")
        && answers(fixture.call("GET", "/api/auth/login-url"), 400, R"({"error":"origin query parameter is required"})"),
        "login address differs");

    int status = 200;
    fixture.respond = [&](const std::string&) {
        portus::FetchResponse response;
        response.status = status;
        response.body = status == 200 ? R"({"accessToken":"never shown","user":{"id":"user-1","displayName":"Person","email":"mail@example.test","role":"admin"}})" : "denied";
        return response;
    };
    require(answers(fixture.call("POST", "/api/auth/exchange", nullptr, "{}"), 400, R"({"error":"authCode is required"})")
        && answers(fixture.call("POST", "/api/auth/exchange", nullptr, "{"), 400, R"({"error":"invalid_json"})")
        && fixture.posted.empty(), "exchange input differs");
    const auto reply = fixture.call("POST", "/api/auth/exchange", nullptr, R"({"authCode":"code"})");
    require(answers(reply, 200, R"({"user":{"id":"user-1","displayName":"Person","email":"mail@example.test","role":"admin"}})")
        && fixture.posted.at("http://cernere.test/api/auth/exchange") == R"({"code":"code"})", "exchange differs");
    require(fixture.pool->statements == std::vector<std::string>{"INSERT INTO users|user-1"}, "more than the ID was stored");
    const auto cookie = header(reply, "Set-Cookie");
    require(cookie.starts_with("actio_token=") && cookie.ends_with("; Max-Age=3600; Path=/; HttpOnly; SameSite=Lax"), "cookie differs");
    const auto token = cookie.substr(12, cookie.find(';') - 12);
    const auto now = portus::now_ms() / 1000;
    const auto claims = access::verifyServiceToken(token, vectors::hmacKey(), now);
    require(claims.at("sub") == "user-1" && claims.at("iss") == "actio" && claims.at("role") == "admin"
        && claims.at("exp").as_number() - claims.at("iat").as_number() == 900, "service token differs");

    const portus::HeaderList jar{{"Cookie", "actio_token=" + token}};
    require(answers(fixture.call("GET", "/api/auth/ws-token", nullptr, {}, "", jar), 200, ("{\"token\":\"" + token + "\"}").c_str())
        && answers(fixture.call("GET", "/api/auth/ws-token"), 401, R"({"error":"Not authenticated"})"), "ws-token differs");
    const auto out = fixture.call("POST", "/api/auth/logout", nullptr, {}, "", jar);
    require(answers(out, 200, R"({"ok":true})") && header(out, "Set-Cookie") == "actio_token=; Max-Age=0; Path=/", "logout differs");

    status = 401;
    require(answers(fixture.call("POST", "/api/auth/exchange", nullptr, R"({"authCode":"code"})"), 401,
        R"({"error":"Cernere exchange failed: 401 denied"})"), "refused code differs");
    fixture.respond = {};
    require(answers(fixture.call("POST", "/api/auth/exchange", nullptr, R"({"authCode":"code"})"), 401, R"({"error":"fetch failed"})"),
        "unreachable Cernere differs");

    AppFixture closed;
    closed.start(true);
    for (const auto& [method, path] : {std::pair("GET", "/api/auth/login-url"), std::pair("POST", "/api/auth/exchange")})
        require(answers(send(closed.app, makeRequest(method, path, "127.0.0.1", "localhost")), 503,
            R"({"error":"Cernere Composite is not configured"})"), "unconfigured login differs");
    require(answers(send(closed.app, makeRequest("GET", "/api/auth/ws-token", "127.0.0.1", "localhost")), 200,
        R"({"token":"","localMode":true})"), "owner ws-token differs");

    Fixture production(false);
    production.settings["NODE_ENV"] = "production";
    production.respond = [](const std::string&) {
        portus::FetchResponse response;
        response.status = 200;
        response.body = R"({"user":{"id":"user-1"}})";
        return response;
    };
    production.start(false, production.pool);
    require(header(production.call("POST", "/api/auth/exchange", nullptr, R"({"authCode":"code"})"), "Set-Cookie").contains("; Secure"),
        "production cookie is not Secure");
}

void checkUsers() {
    Fixture fixture(false);
    fixture.pool->users = {{R"({"id":"user","major":null,"createdAt":"2026-01-01T00:00:00.000Z","groups":[{"id":"g","name":"G","role":"member"}]})",
                            "(0,1)"}};
    require(answers(fixture.call("GET", "/api/auth/users/list"), 401, R"({"error":"No token provided"})"), "anonymous list differs");
    require(answers(fixture.call("GET", "/api/auth/users/list", "user"), 200,
        R"({"users":[{"id":"user","name":"Shown","email":"mail@example.test","role":"general","major":null,"createdAt":"2026-01-01T00:00:00.000Z","groups":[{"id":"g","name":"G","role":"member"}]}]})")
        && fixture.pool->statements.back().ends_with("|user|NULL"), "scoped list differs");
    fixture.call("GET", "/api/auth/users/list", "root", {}, "admin");
    require(fixture.pool->statements.back().ends_with("|NULL|NULL"), "administrator list is scoped");
    for (const auto* method : {"GET", "PUT"}) {
        const std::string path = method == std::string_view("GET") ? "/api/auth/users" : "/api/auth/users/x/role";
        require(answers(fixture.call(method, path), 403, R"({"error":"Forbidden"})")
            && answers(fixture.call(method, path, "user"), 403, R"({"error":"Forbidden"})"), "administrator route open");
    }
    require(!Json::parse(fixture.call("GET", "/api/auth/users", "root", {}, "admin").body).at("users").items().at(0).find("groups")
        && fixture.call("PUT", "/api/auth/users/x/role", "root", {}, "admin").status == 410, "administrator answers differ");
}

void checkProfile() {
    Fixture fixture(false);
    for (const auto& [method, path] : {std::pair("GET", "/api/profile/me"), std::pair("PUT", "/api/profile/me"),
             std::pair("GET", "/api/profile/users/x"), std::pair("GET", "/api/profile/me/roles"),
             std::pair("PUT", "/api/profile/me/roles/g"), std::pair("GET", "/api/profile/groups/g/roles")})
        require(answers(fixture.call(method, path), 401, R"({"error":"Unauthorized"})"), "anonymous profile differs");
    require(answers(fixture.call("GET", "/api/profile/me", "user"), 200,
        R"({"profile":{"userId":"user","name":"login","displayName":"Shown","email":"mail@example.test","avatarUrl":null,"role":"general","bio":"get"},"projectRoles":[{"id":"role-1","groupId":"group","roleName":"Lead"}]})"),
        "profile differs");
    require(answers(fixture.call("PUT", "/api/profile/me", "user", R"({"bio":"b"})"), 200,
        R"({"message":"プロフィールを更新しました","profile":{"userId":"user","displayName":"Shown","bio":"update","avatarUrl":null}})")
        && fixture.gateway->seen == Json::object({{"bio", "b"}, {"userId", "user"}}), "profile update differs");
    fixture.gateway->down = true;
    require(answers(fixture.call("GET", "/api/profile/me", "user"), 502, R"({"error":"fetch failed"})")
        && answers(fixture.call("PUT", "/api/profile/me", "user", "{}"), 502, R"({"error":"fetch failed"})"), "Cernere failure differs");
    require(answers(fixture.call("GET", "/api/profile/groups/group/roles", "user"), 200,
        R"({"roles":[{"id":"role-1","userId":"user","groupId":"group","roleName":"Lead"}]})"), "group roles differ");

    fixture.pool->statements.clear();
    require(fixture.call("GET", "/api/profile/users/user", "user").status == 200
        && fixture.call("GET", "/api/profile/users/peer", "user").status == 200
        && fixture.call("GET", "/api/profile/users/peer", "root", {}, "admin").status == 200, "another person's roles were refused");
    require(fixture.pool->statements.size() == 3 && fixture.pool->statements.at(0).ends_with("|user")
        && fixture.pool->statements.at(1).ends_with("|peer|user") && fixture.pool->statements.at(2).ends_with("|peer"),
        "another person's roles are not limited to shared groups");

    fixture.pool->member = false;
    require(answers(fixture.call("PUT", "/api/profile/me/roles/group", "user", "{"), 403,
        R"({"error":"このグループのメンバーではありません"})"), "membership is checked after the body");
    require(answers(fixture.call("GET", "/api/profile/groups/group/roles", "user"), 403,
        R"({"error":"このグループのメンバーではありません"})")
        && fixture.call("GET", "/api/profile/groups/group/roles", "root", {}, "admin").status == 200, "an outsider read the group's roles");
    fixture.pool->member = true;
    fixture.pool->statements.clear();
    require(answers(fixture.call("PUT", "/api/profile/me/roles/group", "user", R"({"roles":[" Lead ","  "]})"), 200,
        R"({"message":"プロジェクトロールを更新しました","roles":[{"id":"role-1","groupId":"group","roleName":"Lead"}]})"),
        "role change differs");
    require(fixture.pool->statements.size() == 4 && fixture.pool->statements.at(1).ends_with("|user|group")
        && fixture.pool->statements.at(2).ends_with("|user|group|Lead"), "role statements differ");
    for (const char* bad : {R"({"roles":"Lead"})", R"({"roles":[1]})", R"({"roles":["a","a "]})"})
        require(fixture.call("PUT", "/api/profile/me/roles/group", "user", bad).status == 400, "bad roles accepted");
}

struct ActivityLines final : actio::ActivityLog {
    std::vector<std::string> lines;
    void write(std::string_view user, std::string_view name, std::string_view action, std::string_view detail) override {
        lines.push_back(std::string(user) + '|' + std::string(name) + '|' + std::string(action) + '|' + std::string(detail));
    }
    Json recent(std::size_t) override { return Json::array(); }
};

void checkGroupActivity() {
    AppFixture fixture;
    const auto pool = std::make_shared<FixturePool>();
    const auto log = std::make_shared<ActivityLines>();
    fixture.start(true, pool);
    fixture.services->activity = log;
    const auto post = [&](const char* path, const char* body) {
        return send(fixture.app, makeRequest("POST", path, "127.0.0.1", "localhost", {}, body)).status;
    };
    require(post("/api/groups/group/events", R"({"title":"花見","date":"2027-04-01"})") == 201
        && post("/api/groups/group/schedules", R"({"title":"朝会","day":1,"period":2})") == 201, "group entry was not added");
    const std::vector<std::string> expected{"actio-local|Unknown|グループ予定追加|グループ個別予定「花見」が追加されました",
                                            "actio-local|Unknown|グループ予定追加|グループ予定「朝会」が追加されました"};
    require(log->lines == expected, "group activity differs");
    require(post("/api/groups/group/events", "{}") == 400, "empty event accepted");
    pool->member = false;
    require(post("/api/groups/group/schedules", R"({"title":"朝会","day":1,"period":2})") == 403 && log->lines == expected,
        "a refused entry was logged");
}
}

int main() try {
    checkGroupActivity();
    checkSignIn();
    checkUsers();
    checkProfile();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
