// Domain: external-modules
// The external API: who may call, what a key may do, where a secret appears, and the order of task checks.
#include "bcrypt_verify.hpp"
#include "contracts/create_api_client_contract.hpp"
#include "contracts/update_project_task_contract.hpp"
#include "tests/fixture.hpp"

#include <optional>

namespace {
using fixture::Json;
using fixture::require;

const std::string& keyHash() {
    static const auto hash = actio::hashBcrypt("secret");
    return hash;
}

std::string clientRow(std::string_view scopes) {
    return Json::object({{"id", "row"}, {"userId", "owner"}, {"hash", keyHash()}, {"active", true},
                         {"scopes", Json::parse(scopes)}}).dump();
}

void checkHash() {
    const auto& hash = keyHash();
    require(hash.size() == 60 && hash.starts_with("$2b$10$") && actio::verifyBcrypt("secret", hash)
        && !actio::verifyBcrypt("Secret", hash), "bcrypt does not round-trip");
    require(actio::hashBcrypt("secret") != hash, "salt reused");
}

void checkClients() {
    fixture::App app;
    std::string storedHash, storedScopes;
    app.pool->answer = [&](const portus::DbQuery& query, portus::DbResult& result) {
        const auto& p = query.params;
        if (query.sql.starts_with("SELECT 1 FROM api_clients")) {
            if (p.at(0) == "mine" && p.at(1) == "me") result.append({"1"});
        } else if (query.sql.starts_with("INSERT INTO api_clients")) {
            storedHash = *p.at(3);
            storedScopes = *p.at(5);
            const auto row = Json::object({{"id", *p.at(0)}, {"name", *p.at(4)}, {"scopes", Json::parse(*p.at(5))}}).dump();
            result.append({row});
        } else if (query.sql.starts_with("UPDATE api_clients")) {
            require(p.at(1) == "me", "a key was changed without its owner");
            result.append({R"({"id":"mine","name":"Key"})"});
        } else if (query.sql.starts_with("DELETE FROM api_clients")) {
            if (p.at(0) == "mine" && p.at(1) == "me") result.append({"Key"});
        }
    };
    const std::string base = "/api/external/clients";
    const auto created = app.send("POST", base, R"({"name":"New"})");
    const auto client = Json::parse(created.body).at("client");
    const auto& id = client.at("clientId").as_string();
    const auto& secret = client.at("clientSecret").as_string();
    require(created.status == 201 && storedScopes == R"(["calendar","reminders","schedules"])", "default scopes differ");
    require(id.starts_with("scl_") && id.size() == 36 && secret.size() == 64 && actio::verifyBcrypt(secret, storedHash),
        "issued key cannot sign in");
    require(!created.body.contains(storedHash), "the hash left the server");
    app.expect("POST", base, R"({"name":"New","scopes":["tasks"]})", 201, R"("scopes":["tasks"])");
    app.expect("POST", base, R"({"scopes":["x"]})", 400, "name is required");
    app.expect("POST", base, R"({"name":"New","scopes":["calendar","x"]})", 400,
               "Invalid scope: x. Valid scopes: calendar, reminders, schedules, tasks, autonomous-sprint, scrum-master");
    app.expect("POST", base, R"({"name":"New","scopes":"tasks"})", 400, "scopes must be an array");

    const auto again = Json::parse(app.send("POST", base + "/mine/regenerate").body).at("client");
    require(again.at("clientId") != client.at("clientId") && again.at("clientSecret") != client.at("clientSecret"),
        "regenerate kept a credential");
    require(!app.send("PUT", base + "/mine", R"({"name":"Key"})").body.contains("clientSecret"), "update shows a secret");
    app.expect("POST", base + "/other/regenerate", "", 404, "API client not found");
    app.expect("PUT", base + "/other", "{", 404, "API client not found");
    app.expect("PUT", base + "/mine", R"({"scopes":["x"]})", 400, R"({"error":"Invalid scope: x"})");
    app.expect("PUT", base + "/mine", R"({"name":null})", 500, "Internal server error");
    app.expect("DELETE", base + "/other", "", 404, "API client not found");
    app.expect("DELETE", base + "/mine", "", 200, "API client deleted");
    for (const auto& line : app.log->lines)
        require(!line.contains(secret) && !line.contains(id), "a credential reached the activity log");
    require(app.log->lines.size() == 4 && app.log->lines.back() == "me|Unknown|APIクライアント削除|APIクライアント「Key」が削除されました",
        "activity log differs");

    app.identity->principal = {};
    app.expect("GET", base, "", 401, "Authentication required");
    app.expect("POST", base, "{", 401, "Authentication required");
    app.expect("GET", "/api/external/docs", "", 200, "Actio External API");
}

void checkTasks() {
    fixture::App app;
    std::string scopes = R"(["tasks"])";
    std::vector<std::optional<std::string>> written;
    app.pool->answer = [&](const portus::DbQuery& query, portus::DbResult& result) {
        const auto& p = query.params;
        if (query.sql.contains("client_secret_hash")) {
            const auto row = clientRow(scopes);
            result.append({row});
        } else if (query.sql.starts_with("SELECT user_id, title FROM notifications")) {
            if (p.at(0) != "missing") result.append({p.at(0) == "mine" ? "owner" : "other", "T"});
        } else if (query.sql.contains("FROM tasks WHERE id = $1 AND project_id <> ''")) {
            if (p.at(0) == "t") result.append({R"({"id":"t","status":"open"})"});
        } else if (query.sql.starts_with("INSERT INTO tasks") || query.sql.starts_with("UPDATE tasks")) {
            written.clear();
            for (const auto& value : p) written.push_back(value ? std::optional<std::string>(*value) : std::nullopt);
            result.append({R"({"id":"t"})"});
        }
    };
    const std::vector<std::pair<const char*, std::string>> key{{"X-API-Client-ID", "id"}, {"X-API-Client-Secret", "secret"}};
    const std::string base = "/api/external/tasks";
    const auto expect = [&](const char* method, const std::string& path, const std::string& body, int status, const char* text) {
        const auto reply = app.send(method, base + path, body, key);
        require(reply.status == status && reply.body.contains(text), body + " answered " + reply.body);
    };
    app.expect("POST", base, "{", 401, "headers are required");
    require(app.send("POST", base, "{", {{"X-API-Client-ID", "id"}, {"X-API-Client-Secret", "no"}}).status == 401, "wrong secret accepted");
    expect("GET", "", "", 400, "project is required");
    expect("GET", "/private", "", 404, "Task not found");
    expect("POST", "", "{}", 400, "projectId is required");
    expect("POST", "", R"({"project_id":"p"})", 400, "title is required");
    expect("POST", "", R"({"projectId":"p","title":"A","priority":"x"})", 400, "ownerId is required");
    expect("POST", "", R"({"projectId":"p","title":"A","ownerId":"o","priority":"x","deadline":"x"})", 400, "priority must be");
    expect("POST", "", R"({"projectId":"p","title":"A","ownerId":"o","deadline":"x"})", 400, "Invalid deadline");
    expect("POST", "", R"({"projectId":"p","title":"A","ownerId":"o","deadline":"2027-01-08"})", 201, "task");
    require(written.at(5) == "medium" && written.at(6) == "2027-01-08T00:00:00.000Z" && !written.at(4) && !written.at(7),
        "task defaults differ");
    expect("POST", "", R"({"projectId":"p","title":"A","ownerId":"o","deadline":0})", 201, "task");
    require(!written.at(6), "a zero deadline is no deadline");
    expect("POST", "", R"({"projectId":"p","title":"A","ownerId":"o","deadline":1799366400123})", 201, "task");
    require(written.at(6) == "2027-01-08T00:00:00.123Z", "a numeric deadline is epoch milliseconds");
    expect("PUT", "/private", "{", 404, "Task not found");
    expect("PUT", "/t", "{", 400, "invalid_json");
    expect("PUT", "/t", R"({"status":"x","priority":"x"})", 400, "status must be");
    expect("PUT", "/t", R"({"priority":null})", 400, "priority must be");
    expect("PUT", "/t", R"({"title":"x"})", 400, "at least one of");
    expect("PUT", "/t", R"({"status":"doing","estimatedMinutes":null})", 200, "task");
    require(written.at(1) == "in_progress" && !written.at(2) && written.at(3) == "true" && !written.at(4), "task update differs");

    scopes = R"(["reminders"])";
    expect("PUT", "/t", "{", 403, R"("grantedScopes":["reminders"])");
    const std::pair<const char*, int> notifications[] = {{"missing", 404}, {"foreign", 403}, {"mine", 200}};
    for (const auto& [id, status] : notifications)
        require(app.send("POST", std::string("/api/external/reminders/notifications/") + id + "/read", "", key).status == status, id);
    require(app.log->lines.empty(), "the external API wrote an activity log Node does not write");
}

void checkContracts() {
    using namespace actio::contracts;
    fixture::App app;
    const auto connection = app.pool->acquire({});
    const actio::collab::Session db{*connection, {}};
    const auto key = [](Json scopes) {
        return Json::object({{"clientId", "scl_x"}, {"clientSecret", std::string(64, 'a')}, {"scopes", std::move(scopes)}});
    };
    const auto asked = Json::object({{"scopes", Json::array({"tasks"})}});
    require(create_api_client.post(key(Json::array({"calendar"})), db, "me", Json::object())
        && create_api_client.post(key(Json::array({"tasks"})), db, "me", asked)
        && !create_api_client.post(key(Json::array({"tasks"})), db, "me", Json::object()), "C-143 differs");

    const auto task = [](const char* status, Json completed) {
        return Json::object({{"id", "t"}, {"projectId", "p"}, {"status", status}, {"completedAt", std::move(completed)}});
    };
    const auto change = [&](Json before, Json after) {
        return update_project_task.post({std::move(before), std::move(after)}, db, "t", [&]() -> const Json& { return asked; });
    };
    require(change(task("open", {}), task("done", "now")) && change(task("done", "now"), task("open", {}))
        && !change(task("open", {}), task("done", {})) && !change(task("done", "now"), task("open", "now")), "C-144 differs");
}
}

int main() {
    return fixture::run([] {
        checkHash();
        checkClients();
        checkTasks();
        checkContracts();
    });
}
