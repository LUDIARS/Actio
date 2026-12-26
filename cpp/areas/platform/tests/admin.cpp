// Domain: administration
// The administration and settings routes: who may enter, what each refuses, and that secrets stay masked.
#include <cstdio>
#include "actio/access/cernere.hpp"
#include "contracts/is_table_name_contract.hpp"
#include "harness.hpp"
#include "input.hpp"
#include "rate_limit.hpp"
#include "table_json.hpp"

namespace actio { void register_platform(Area& area); }

namespace {
using namespace platform_test;

// Answers by the first fragment found in the SQL and remembers what ran.
struct ScriptedPool final : portus::DbPool {
    std::vector<std::pair<std::string, std::vector<std::vector<std::optional<std::string>>>>> answers;
    std::vector<std::string> statements;
    std::vector<portus::DbColumnView> columns;
    bool down = false;

    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(ScriptedPool& pool) : pool_(pool) {}
        void begin(portus::DbDeadline) override { pool_.statements.push_back("BEGIN"); }
        void commit(portus::DbDeadline) override { pool_.statements.push_back("COMMIT"); }
        void rollback(portus::DbDeadline) override { pool_.statements.push_back("ROLLBACK"); }

    private:
        ScriptedPool& pool_;
        void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult& result) override {
            std::string line(query.sql);
            for (const auto& value : query.params) line += '|' + std::string(value.value_or("NULL"));
            pool_.statements.push_back(line);
            if (result.wants_metadata()) result.describe(pool_.columns);
            for (const auto& [fragment, rows] : pool_.answers) {
                if (!query.sql.contains(fragment)) continue;
                for (const auto& row : rows) {
                    std::vector<portus::DbText> fields;
                    for (const auto& value : row) fields.push_back(value ? portus::DbText(*value) : portus::DbText());
                    result.append(fields);
                }
                return;
            }
        }
    };

    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override {
        if (down) throw portus::DbDisconnected("no connection");
        return std::make_unique<Connection>(*this);
    }
    bool ran(std::string_view fragment) const {
        for (const auto& line : statements) {
            if (line.contains(fragment)) return true;
        }
        return false;
    }
};

struct Directory final : actio::UserDirectory {
    std::map<std::string, User> known;
    User find(std::string_view id) override {
        const std::string key(id);
        const auto found = known.find(key);
        return found != known.end() ? found->second : User{key, "user-" + key.substr(0, 8), key + "@unknown.local", "general"};
    }
};

struct Cernere final : actio::access::CernereGateway {
    Answer answer;
    std::string asked;
    std::vector<Answer> request(std::string_view module, std::string_view action, std::vector<Json> payloads) override {
        asked = std::string(module) + '.' + std::string(action) + ' ' + payloads.at(0).at("userId").as_string();
        return std::vector<Answer>(payloads.size(), answer);
    }
};

struct Fixture {
    std::shared_ptr<ScriptedPool> pool = std::make_shared<ScriptedPool>();
    std::shared_ptr<FixedIdentity> identity = std::make_shared<FixedIdentity>();
    std::shared_ptr<Directory> users = std::make_shared<Directory>();
    std::shared_ptr<RecordedActivity> activity = std::make_shared<RecordedActivity>();
    std::shared_ptr<actio::Services> services;
    std::unique_ptr<Client> client;

    explicit Fixture(Settings settings = {}, actio::Fetch fetch = {}) {
        services = platform_test::services(false, std::move(settings), pool);
        services->identity = identity;
        services->users = users;
        services->activity = activity;
        if (fetch) services->fetch = std::move(fetch);
        client = std::make_unique<Client>(actio::assembleApp("9.9.9", services, {{"platform", actio::register_platform}}));
    }
    void as(const char* id, const char* role) { identity->principal = {id, "Name", "", role, actio::Access::Token}; }
    portus::Reply send(const char* method, std::string target, std::string body = {}) const {
        return client->send({.method = method, .target = std::move(target), .body = std::move(body)});
    }
    Json command(const char* module, const char* action, const Json& payload) const {
        for (const auto& command : client->app().commands) {
            if (command.module != module || command.action != action) continue;
            actio::Call call(*services, identity->principal, std::chrono::steady_clock::now() + std::chrono::seconds(5));
            return command.run(call, payload);
        }
        throw std::runtime_error("command missing");
    }
};

void expect(const portus::Reply& reply, int status, std::string_view body, const char* message) {
    if (reply.status == status && reply.body == body) return;
    std::fprintf(stderr, "%d %s\n", reply.status, reply.body.c_str());
    throw std::runtime_error(message);
}

void checkRoles() {
    Fixture fixture;
    const std::vector<std::pair<const char*, const char*>> administrators{
        {"GET", "/api/settings"}, {"PUT", "/api/settings"}, {"GET", "/api/settings/export"}, {"GET", "/api/settings/other"},
        {"GET", "/api/secrets/status"}, {"GET", "/api/secrets/keys"}, {"GET", "/api/secrets/value/X"}, {"POST", "/api/secrets/refresh"},
        {"PUT", "/api/secrets/X"}, {"DELETE", "/api/secrets/X"}, {"GET", "/api/admin/db/tables"}, {"GET", "/api/admin/db/tables/x"},
        {"DELETE", "/api/admin/db/tables"}, {"GET", "/api/admin/activity-logs"}};
    const std::vector<std::pair<const char*, const char*>> modules{
        {"GET", "/api/admin/modules"}, {"POST", "/api/admin/modules/example/enable"}, {"POST", "/api/admin/modules/example/disable"},
        {"POST", "/api/admin/modules/example/uninstall"}};
    for (const auto& [method, path] : administrators) expect(fixture.send(method, path), 403, R"({"error":"Forbidden"})", "anonymous entered");
    for (const auto& [method, path] : modules) expect(fixture.send(method, path), 401, R"({"error":"Authentication required"})", "anonymous module access");
    for (const char* path : {"/api/user-prefs", "/api/user-prefs/a", "/api/tasks/plugins", "/api/admin/modules/manifests"})
        expect(fixture.send("GET", path), 401, R"({"error":"Authentication required"})", "anonymous read");
    fixture.as("u", "general");
    for (const auto& [method, path] : administrators) expect(fixture.send(method, path), 403, R"({"error":"Forbidden"})", "general entered");
    for (const auto& [method, path] : modules) expect(fixture.send(method, path), 403, R"({"error":"Admin role required"})", "general module access");
    require(fixture.pool->statements.empty(), "a refused request reached the database");
}

void checkModuleAdministrator() {
    Fixture production({{"NODE_ENV", "production"}});
    production.as("u", "admin");
    expect(production.send("GET", "/api/admin/modules"), 403, R"({"error":"Admin verification unavailable"})", "unverified admin entered");
    production.users->known["u"] = {"u", "U", "u@example.invalid", "admin"};
    expect(production.send("GET", "/api/admin/modules"), 403, R"({"error":"Admin verification unavailable"})", "a known user stood in for Cernere");
    const auto cernere = std::make_shared<Cernere>();
    production.services->users = actio::access::makeCernereUsers(cernere);
    for (const char* profile : {R"({"role":"general"})", R"({"role":""})", R"({"displayName":"U"})"}) {
        cernere->answer = {Json::parse(profile), std::nullopt};
        expect(production.send("GET", "/api/admin/modules"), 403, R"({"error":"Admin role required"})", "Cernere's role was ignored");
    }
    cernere->answer = {Json::parse(R"({"displayName":"U","email":"u@example.invalid","role":"admin"})"), std::nullopt};
    require(production.services->users->find("u").role == "admin" && production.send("GET", "/api/admin/modules").status == 200, "verified admin refused");
    // The answer above is cached by now. Losing the role, or Cernere, still closes the door at once.
    cernere->answer.payload = Json::parse(R"({"role":"general"})");
    expect(production.send("GET", "/api/admin/modules"), 403, R"({"error":"Admin role required"})", "a cached role was trusted");
    for (const auto& answer : {actio::access::CernereGateway::Answer{{}, "Request timeout"}, actio::access::CernereGateway::Answer{}}) {
        cernere->answer = answer;
        expect(production.send("GET", "/api/admin/modules"), 403, R"({"error":"Admin verification unavailable"})", "unverified admin entered");
    }
    require(cernere->asked == "profile.get u", "the role was asked for differently");

    Fixture fixture;
    fixture.as("u", "admin");
    fixture.pool->answers = {
        {"FROM module_installations", {{"example", "p", "1", R"({"id":"example"})", "2026-12-01T00:00:00.000Z"}}},
        {"SELECT scope_type", {{"group", "g", "f", "2026-12-02T00:00:00.000Z", std::nullopt}}}};
    expect(fixture.send("GET", "/api/admin/modules"), 200,
        R"({"modules":[{"moduleId":"example","packageName":"p","packageVersion":"1","manifest":{"id":"example"},"installedAt":"2026-12-01T00:00:00.000Z",)"
        R"("globalEnabled":true,"loaded":true,"states":[{"scopeType":"group","scopeId":"g","enabled":false,"changedAt":"2026-12-02T00:00:00.000Z","changedBy":null}]}]})",
        "module list differs");
    expect(fixture.send("POST", "/api/admin/modules/other/enable", "{"), 404, R"({"error":"Module \"other\" not installed"})", "404 came after the body");
    expect(fixture.send("POST", "/api/admin/modules/example/enable", "{"), 400, R"({"error":"invalid_json"})", "broken body differs");
    expect(fixture.send("POST", "/api/admin/modules/example/disable", "null"), 400, R"({"error":"Invalid JSON body"})", "null body switched the module");
    expect(fixture.send("POST", "/api/admin/modules/example/enable", R"({"scopeType":"team"})"), 400,
        R"({"error":"scopeType must be 'global', 'group', or 'user'"})", "scope type differs");
    expect(fixture.send("POST", "/api/admin/modules/example/enable", R"({"scopeType":"group"})"), 400,
        R"({"error":"scopeId is required for a group or user scope"})", "a group was switched without naming it");
    require(!fixture.pool->ran("INSERT INTO module_states"), "a refused switch was stored");
    expect(fixture.send("POST", "/api/admin/modules/example/disable", "{}"), 200,
        R"({"ok":true,"moduleId":"example","scopeType":"global","scopeId":null,"enabled":false})", "switch answer differs");
    require(fixture.pool->ran("|example|global|NULL|f|u"), "switch was not stored");

    fixture.pool->answers = {{"SELECT enabled", {{"f"}}}};
    expect(fixture.send("GET", "/api/example/hello"), 503, R"({"error":"Module example is disabled"})", "disabled module answered");
    fixture.pool->answers.clear();
    require(fixture.send("GET", "/api/example/hello").status == 200 && fixture.send("GET", "/api/example/nope").status == 404
        && fixture.send("GET", "/api/example/hello/me").body.contains("Hello, "), "example routes differ");
    require(fixture.command("example", "ping", {}).at("pong") == Json(true)
        && fixture.activity->lines.back() == "u||example.ping|pinged by user-u", "ping differs");
    expect(fixture.send("POST", "/api/admin/modules/example/uninstall"), 200, R"({"ok":true,"moduleId":"example","uninstalled":true})", "uninstall differs");
    expect(fixture.send("GET", "/api/example/hello"), 503, R"({"error":"Module example is not installed"})", "uninstalled module answered");
    require(fixture.send("POST", "/api/admin/modules/example/uninstall").status == 404, "uninstalled twice");

    // Node dropped this address, so it is unknown here too.
    require(fixture.send("POST", "/api/admin/modules/install-package", R"({"packageName":"p","packageVersion":"1"})").status == 404,
        "install address still answers");
}

void checkSettings() {
    Fixture fixture;
    fixture.as("u", "admin");
    fixture.pool->answers = {{"SELECT key, value FROM app_settings", {{"app.name", "Mine"}, {"x", "1"}}}};
    const std::string merged = R"("settings":{"session.refreshTokenDays":"30","session.accessTokenMinutes":"60","app.name":"Mine","x":"1"})";
    expect(fixture.send("GET", "/api/settings"), 200, "{" + merged + "}", "settings differ");
    for (const char* body : {"", "{"})
        expect(fixture.send("PUT", "/api/settings", body), 400, R"({"error":"invalid_json"})", "unreadable body differs");
    for (const char* body : {"{}", "null", "[]", R"({"settings":"x"})", R"({"settings":null})"})
        expect(fixture.send("PUT", "/api/settings", body), 400, R"({"error":"settings オブジェクトが必要です"})", "settings type differs");
    fixture.pool->statements.clear();
    expect(fixture.send("PUT", "/api/settings", R"({"settings":{"a":"1","skipped":2}})"), 200,
        "{" + merged + R"(,"message":"設定を保存しました"})", "saved settings differ");
    require(fixture.pool->ran("|a|1") && !fixture.pool->ran("|skipped|") && fixture.pool->ran("COMMIT"), "wrong settings stored");
    require(fixture.activity->lines.back() == "u|Unknown|アプリ設定更新|アプリ設定が更新されました（a, skipped）", "settings log differs");
    fixture.pool->down = true;
    expect(fixture.send("GET", "/api/settings"), 500, R"({"error":"設定の取得に失敗しました"})", "lost database differs");
    fixture.pool->down = false;

    const auto refused = [&](const Json& payload) {
        try { fixture.command("admin", "update_settings", payload); } catch (const std::exception& error) { return std::string(error.what()); }
        return std::string();
    };
    require(refused({}) == "settings オブジェクトが必要です" && refused(Json::parse(R"({"settings":{}})")) == "管理者権限が必要です", "command order differs");
    fixture.users->known["u"] = {"u", "Boss", "u@example.invalid", "admin"};
    require(fixture.command("admin", "update_settings", Json::parse(R"({"settings":{"b":"2"}})")).at("message") == Json("設定を保存しました")
        && fixture.activity->lines.back() == "u|Boss|アプリ設定更新|アプリ設定が更新されました（b）", "command differs");
}

void checkExport() {
    Fixture fixture;
    fixture.as("u", "admin");
    fixture.pool->columns = {{"n", 23}};
    fixture.pool->answers = {{"information_schema.tables", {{"t"}, {"bad name"}}}, {"FETCH", {{"1"}, {std::nullopt}}}};
    const auto reply = fixture.send("GET", "/api/settings/export");
    require(reply.status == 200 && header(reply, "content-disposition").starts_with("attachment; filename=\"actio-export-20")
        && reply.body.ends_with("  \"dialect\": \"postgres\",\n  \"tables\": {\n    \"t\": [\n      {\n        \"n\": 1\n      },\n      {\n        \"n\": null\n      }\n    ]\n  }\n}"),
        "export differs");
    require(!fixture.pool->ran("bad name"), "an unquotable table was read");
}

void checkDatabaseViewer() {
    Fixture fixture;
    fixture.as("u", "admin");
    expect(fixture.send("GET", "/api/admin/db/tables/a%22b"), 400, R"({"error":"無効なテーブル名です"})", "quote accepted");
    expect(fixture.send("GET", "/api/admin/db/tables/t"), 404, R"({"error":"テーブルが見つかりません"})", "missing table differs");
    fixture.pool->columns = {{"a", 20}, {"b", 3802}};
    fixture.pool->answers = {{"information_schema.columns", {{"a"}, {"b"}}}, {"COUNT(*)", {{"7"}}}, {"SELECT * FROM", {{"12", "[1]"}}}};
    expect(fixture.send("GET", "/api/admin/db/tables/t?limit=900&offset=2x"), 200,
        R"({"table":"t","columns":["a","b"],"rows":[{"a":"12","b":[1]}],"totalRows":7,"limit":500,"offset":2})", "table page differs");
    require(fixture.pool->ran("|500|2"), "page bounds differ");
    for (const char* query : {"limit=-1", "limit=abc", "offset=-1", "offset=x"})
        require(fixture.send("GET", std::string("/api/admin/db/tables/t?") + query).status == 500, "bad page accepted");
    const auto& holds = actio::contracts::is_table_name_contract.post;
    for (const char* name : {"a", "_a1", "1a", "a b", "a\"", ""}) require(holds(actio::platform::isTableName(name), name), "C-124 differs");
    require(!holds(true, "a\"b") && !actio::platform::isTableName("1a"), "C-124 accepts a quote");
}

void checkSecrets() {
    Fixture plain;
    plain.as("u", "admin");
    expect(plain.send("GET", "/api/secrets/status"), 200,
        R"({"infisicalEnabled":false,"externalProviderEnabled":false,"ssmEnabled":false,"providerType":"env","cachedSecretCount":0})", "status differs");
    require(plain.send("GET", "/api/secrets/value/X").status == 400 && plain.send("POST", "/api/secrets/refresh").status == 400, "provider check missing");
    expect(plain.send("PUT", "/api/secrets/X"), 410, R"({"error":"secret_writes_removed"})", "secret write differs");

    Fixture vault({{"ACTIO_SECRET_KEYS", "JWT_SECRET"}, {"EXCUBITOR_URL", "http://127.0.0.1:1"}, {"EXCUBITOR_AGENT_TOKEN", "agent"}},
        [](const std::string&, const portus::FetchRequest&) {
            portus::FetchResponse response;
            response.status = 200;
            response.body = R"({"source":"vault","secrets":{"JWT_SECRET":"hidden-value"}})";
            return response;
        });
    vault.as("u", "admin");
    expect(vault.send("GET", "/api/secrets/keys"), 200, R"({"keys":[{"key":"JWT_SECRET","scope":"shared","hasValue":true}]})", "keys differ");
    expect(vault.send("GET", "/api/secrets/value/JWT_SECRET"), 200, R"({"key":"JWT_SECRET","masked":"hidd****","length":12})", "mask differs");
    expect(vault.send("GET", "/api/secrets/value/NONE_SET"), 404, R"({"error":"シークレット \"NONE_SET\" が見つかりません"})", "missing secret differs");
    expect(vault.send("POST", "/api/secrets/refresh"), 200, R"({"message":"シークレットをリフレッシュしました","cachedSecretCount":1})", "refresh differs");
}

void checkPreferences() {
    Fixture fixture;
    fixture.as("u", "general");
    fixture.pool->answers = {{"SELECT key, value FROM user_preferences", {{"a", "1"}}}, {"SELECT value FROM user_preferences", {{"1"}}}};
    expect(fixture.send("GET", "/api/user-prefs"), 200, R"({"preferences":{"a":"1"}})", "list differs");
    expect(fixture.send("GET", "/api/user-prefs/a"), 200, R"({"key":"a","value":"1"})", "read differs");
    expect(fixture.send("GET", "/api/user-prefs/" + std::string(129, 'a')), 400, R"({"error":"Invalid key"})", "long key accepted");
    fixture.pool->statements.clear();
    expect(fixture.send("PUT", "/api/user-prefs", "{"), 400, R"({"error":"invalid_json"})", "broken body differs");
    expect(fixture.send("PUT", "/api/user-prefs", "{}"), 400, R"({"error":"preferences object is required"})", "missing object accepted");
    expect(fixture.send("PUT", "/api/user-prefs", R"({"preferences":{"a":"1","b c":"2"}})"), 400, R"({"error":"Invalid key: b c"})", "bad key accepted");
    expect(fixture.send("PUT", "/api/user-prefs", R"({"preferences":{"a":"1","b":2}})"), 400, R"({"error":"Invalid value for b"})", "number accepted");
    expect(fixture.send("PUT", "/api/user-prefs", R"({"preferences":{"a":")" + std::string(1025, 'x') + R"("}})"), 400,
        R"({"error":"Invalid value for a"})", "long value accepted");
    require(fixture.pool->statements.empty(), "a refused change was stored");
    require(fixture.send("PUT", "/api/user-prefs", R"({"preferences":{"a":"1"}})").status == 200 && fixture.pool->ran("|u|a|1"), "change not stored");
    expect(fixture.send("DELETE", "/api/user-prefs/a"), 200, R"({"ok":true})", "delete differs");
    fixture.pool->answers.clear();
    expect(fixture.send("GET", "/api/user-prefs/a"), 200, R"({"key":"a","value":null})", "missing key differs");
}

void checkInformation() {
    Fixture fixture;
    const auto ready = Json::parse(fixture.send("GET", "/api/ready").body);
    require(ready.at("ok") == Json(true) && ready.at("status") == Json("ok") && ready.at("version") == Json("9.9.9") && ready.at("db_status") == Json("connected")
        && ready.at("redis_status") == Json("not_configured") && fixture.pool->statements == std::vector<std::string>{"SELECT 1 AS ok"}, "readiness differs");
    fixture.pool->down = true;
    const auto lost = fixture.send("GET", "/api/health");
    require(lost.status == 503 && Json::parse(lost.body).at("status") == Json("degraded")
        && Json::parse(lost.body).at("db_status") == Json("disconnected"), "degraded readiness differs");
    require(Json::parse(lost.body).at("ok") == Json(true) && !Json::parse(lost.body).find("db_error"), "the health answer tells why the database failed");
    require(Json::parse(fixture.send("GET", "/").body).at("version") == Json("1.0.0")
        && Json::parse(fixture.send("GET", "/.well-known/corpus-service.json").body).at("corpusApi") == Json(2), "service description differs");

    fixture.as("u", "admin");
    for (const auto& [query, limit] : std::vector<std::pair<std::string, std::size_t>>{
            {"", 50}, {"?limit=", 50}, {"?limit=abc", 50}, {"?limit=0", 50}, {"?limit=-3", 1}, {"?limit=7x", 7}, {"?limit=999", 200}}) {
        expect(fixture.send("GET", "/api/admin/activity-logs" + query), 200, R"({"logs":["entry"]})", "activity log differs");
        require(fixture.activity->limit == limit, "activity limit differs");
    }
}

void checkRateLimit() {
    actio::platform::RateLimit limit(2, std::chrono::seconds(10));
    require(limit.count("a", 1000).remaining == 1 && limit.count("a", 1000).remaining == 0, "quota differs");
    const auto refused = limit.count("a", 1500);
    require(!refused.allowed && refused.retryAfterSeconds == 10 && limit.count("b", 1500).allowed, "limit differs");
    require(limit.count("a", 11000).allowed, "window did not end");

    Fixture fixture;
    for (int used = 1; used <= 5; ++used) {
        const auto reply = used % 2 ? fixture.send("GET", "/api/setup/status") : fixture.send("PUT", "/api/setup/local-config");
        require(reply.status == (used % 2 ? 200 : 410) && header(reply, "x-ratelimit-remaining") == std::to_string(5 - used), "setup quota differs");
    }
    const auto sixth = fixture.send("GET", "/api/setup/status");
    expect(sixth, 429, R"({"error":"Too many requests. Please try again later."})", "sixth request passed");
    require(header(sixth, "retry-after") == "900" && header(sixth, "x-ratelimit-limit") == "5", "limit headers differ");
    require(fixture.client->send({.target = "/api/setup/status", .headers = {{"X-Forwarded-For", "192.0.2.1, x"}}}).status == 200, "callers share one quota");
    Fixture testing({{"NODE_ENV", "test"}});
    for (int used = 0; used < 7; ++used) require(testing.send("GET", "/api/setup/status").status == 200, "limited in a test environment");
}

void checkInput() {
    using actio::platform::parseLeadingInteger;
    require(parseLeadingInteger(" -12abc") == -12 && parseLeadingInteger("0x10") == 0 && !parseLeadingInteger("") && !parseLeadingInteger("-"),
        "parseInt differs");
    using actio::platform::columnJson;
    require(columnJson("t", 16) == Json(true) && columnJson("1.5", 701) == Json(1.5) && columnJson("NaN", 701).dump() == "null"
        && columnJson("9007199254740993", 20) == Json("9007199254740993") && columnJson("2026-12-01 00:00:00", 1114) == Json("2026-12-01 00:00:00")
        && columnJson(std::nullopt, 23).is_null() && columnJson(R"({"a":1})", 3802).at("a") == Json(1), "column conversion differs");
    require(actio::platform::prettyJson(Json::parse(R"({"a":[],"b":{},"c":[1,{"d":"x"}]})"))
        == "{\n  \"a\": [],\n  \"b\": {},\n  \"c\": [\n    1,\n    {\n      \"d\": \"x\"\n    }\n  ]\n}", "indentation differs");
}
}

int main() try {
    checkRoles();
    checkModuleAdministrator();
    checkSettings();
    checkExport();
    checkDatabaseViewer();
    checkSecrets();
    checkPreferences();
    checkInformation();
    checkRateLimit();
    checkInput();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
