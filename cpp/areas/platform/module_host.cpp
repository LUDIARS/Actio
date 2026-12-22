// The module SDK's host (src/plugins). Modules are npm packages, which this backend cannot load, so the only
// module is the bundled example. Its installation row and its enabled states are the ones Node uses.
#include <atomic>
#include <cstdio>
#include <optional>
#include "actio/access/cernere.hpp"
#include "all_rows.hpp"
#include "input.hpp"
#include "portus/id.hpp"
#include "portus/postgres_transaction.hpp"
#include "portus/util.hpp"
#include "routes.hpp"
#include "write_input.hpp"

namespace actio::platform {
namespace {
using portus::Json;
using portus::Reply;

constexpr const char* example_id = "example";

struct ModuleHost {
    // Uninstalling lasts until the next start; the rows stay for the audit trail.
    std::atomic<bool> loaded{true};
    std::atomic<bool> recorded{false};
    bool has(std::string_view id) const { return id == example_id && loaded; }
};

Json exampleManifest() {
    return Json::object({
        {"id", example_id}, {"name", "Example Module (PoC)"},
        {"description", "Phase 1 で SDK 動作を確認するための例示モジュール"},
        {"version", "0.1.0"}, {"schedulaApiVersion", "^1.0.0"}, {"depends", Json::array()}, {"scope", "global"},
        {"basePath", "/api/example"}, {"tables", Json::array()}, {"userData", Json::array({"greetingStyle"})},
        {"wsCommands", Json::array({"ping"})}});
}

// Node writes this row while it starts. The pool opens only after the areas registered, so it waits for the first use.
void recordInstallation(Call& call, ModuleHost& host) {
    if (host.recorded) return;
    const auto id = portus::uuidv4(), manifest = exampleManifest().dump();
    call.db().query({
        "INSERT INTO module_installations (id, module_id, package_name, package_version, manifest, installed_at) "
        "VALUES ($1, $2, 'actio-example-module', '0.1.0', $3::jsonb, statement_timestamp() AT TIME ZONE 'UTC') "
        "ON CONFLICT (module_id) DO UPDATE SET package_name = EXCLUDED.package_name, "
        "package_version = EXCLUDED.package_version, manifest = EXCLUDED.manifest",
        {id, example_id, manifest}, 1}, call.deadline);
    host.recorded = true;
}

bool isEnabled(Call& call, std::string_view module) {
    const auto rows = call.db().query({
        "SELECT enabled FROM module_states WHERE module_id = $1 AND scope_type = 'global' LIMIT 1", {module}, 1},
        call.deadline);
    return rows.empty() || rows.front().at(0) == "t";
}

// The role as Cernere states it now, or nothing when Cernere did not answer. Asked every time: a cached user can
// come from the caller's own token, which must not vouch for itself here.
std::optional<std::string> verifiedRole(Call& call) {
    try {
        const auto profile = access::fetchProfile(call.services, call.principal.id);
        if (!profile.is_object()) return std::nullopt;
        const auto& role = profile.at("role").as_string();
        return role.empty() ? "general" : role;
    } catch (const access::CernereError& error) {
        std::fprintf(stderr, "[admin] Cernere did not verify the role: %s\n", error.what());
        return std::nullopt;
    }
}

void requireAdministrator(Call& call) {
    const auto role = verifiedRole(call);
    if (!role && call.services.setting("NODE_ENV") == "production") {
        std::fprintf(stderr, "[admin] Cernere did not answer, refusing admin access\n");
        throw HttpReject(403, "Admin verification unavailable");
    }
    if (role.value_or(call.principal.role) != "admin") throw HttpReject(403, "Admin role required");
}

// A timestamp column, which holds UTC without a zone, in the form Node prints a Date.
std::string isoSql(const std::string& column) {
    return "to_char(date_trunc('milliseconds', " + column + R"sql(), 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'))sql";
}

Json textOrNull(const std::optional<std::string>& value) { return value ? Json(*value) : Json(); }

Reply listModules(HttpCall& call, ModuleHost& host) {
    requireAdministrator(call);
    recordInstallation(call, host);
    const auto installed = call.db().query({
        "SELECT module_id, package_name, package_version, manifest, " + isoSql("installed_at")
        + " FROM module_installations", {}, portus::db_max_rows}, call.deadline);
    auto modules = Json::array();
    for (const auto& row : installed) {
        const auto id = row.at(0).value();
        auto states = Json::array();
        const auto rows = readAllRows(call.db(), call.deadline,
            "SELECT scope_type, scope_id, enabled, " + isoSql("changed_at") + ", changed_by "
            "FROM module_states WHERE module_id = $1", {id}, shortRows);
        for (const auto& state : rows)
            states.push_back(Json::object({
                {"scopeType", state.at(0).value()}, {"scopeId", textOrNull(state.at(1))},
                {"enabled", state.at(2) == "t"}, {"changedAt", textOrNull(state.at(3))},
                {"changedBy", textOrNull(state.at(4))}}));
        modules.push_back(Json::object({
            {"moduleId", id}, {"packageName", row.at(1).value()}, {"packageVersion", row.at(2).value()},
            {"manifest", Json::parse(row.at(3).value())}, {"installedAt", textOrNull(row.at(4))},
            {"globalEnabled", isEnabled(call, id)}, {"loaded", host.has(id)}, {"states", std::move(states)}}));
    }
    return privateJson(Json::object({{"modules", std::move(modules)}}));
}

std::string installedModule(HttpCall& call, const ModuleHost& host) {
    requireAdministrator(call);
    auto id = call.param("id");
    if (!host.has(id)) throw HttpReject(404, "Module \"" + id + "\" not installed");
    return id;
}

Reply switchModule(HttpCall& call, const ModuleHost& host, bool enabled) {
    const auto id = installedModule(call, host);
    const auto body = jsonBody(call);
    // Node fails on a null body; it must not switch the module for everyone here either.
    if (body.is_null()) throw HttpReject(400, "Invalid JSON body");
    const auto scopeType = body.at("scopeType").is_null() ? Json("global") : body.at("scopeType");
    const auto scopeId = body.at("scopeId");
    if (scopeType != Json("global") && scopeType != Json("group") && scopeType != Json("user"))
        throw HttpReject(400, "scopeType must be 'global', 'group', or 'user'");
    if (!scopeId.is_null() && !validString(scopeId)) throw HttpReject(400, "scopeId must be a string");
    const auto scope = scopeId.is_null() ? portus::DbText() : portus::DbText(scopeId.as_string());
    const portus::DbText flag(enabled ? "t" : "f");

    portus::run_postgres_transaction(call.db(), call.deadline, {}, [&](portus::PostgresTransaction& transaction) {
        auto& connection = transaction.connection();
        // Without a scopeId Node takes any row of that scope type.
        const auto found = connection.query({
            "SELECT id FROM module_states WHERE module_id = $1 AND scope_type = $2 "
            "AND ($3::text IS NULL OR scope_id = $3::text) LIMIT 1 FOR UPDATE",
            {id, scopeType.as_string(), scope}, 1}, call.deadline);
        if (!found.empty()) {
            connection.query({
                "UPDATE module_states SET enabled = $2::boolean, changed_at = statement_timestamp() AT TIME ZONE 'UTC', "
                "changed_by = $3 WHERE id = $1", {found.front().at(0).value(), flag, call.principal.id}, 1}, call.deadline);
            return;
        }
        const auto row = portus::uuidv4();
        connection.query({
            "INSERT INTO module_states (id, module_id, scope_type, scope_id, enabled, changed_at, changed_by) "
            "VALUES ($1, $2, $3, $4, $5::boolean, statement_timestamp() AT TIME ZONE 'UTC', $6)",
            {row, id, scopeType.as_string(), scope, flag, call.principal.id}, 1}, call.deadline);
    });
    return privateJson(Json::object({{"ok", true}, {"moduleId", id}, {"scopeType", scopeType}, {"scopeId", scopeId},
                                     {"enabled", enabled}}));
}

// Node answers this way for a package its resolver does not find (design N3).
Reply installPackage(HttpCall& call) {
    const auto body = call.bodyOrNull();
    if (!truthy(body.at("packageName")) || !truthy(body.at("packageVersion")))
        throw HttpReject(400, "body must contain packageName and packageVersion");
    const auto& name = body.at("packageName");
    throw HttpReject(500, "failed to dynamic-import \"" + (name.is_string() ? name.as_string() : name.dump())
        + "\": this backend cannot load npm packages. "
          "Ensure the package is installed and exports a ModuleDefinition as default.");
}

// Every address below /api/example first asks whether the module is there and switched on.
HttpHandler gated(std::shared_ptr<ModuleHost> host, HttpHandler handler) {
    return [host = std::move(host), handler = std::move(handler)](HttpCall& call) {
        if (!host->has(example_id)) throw HttpReject(503, "Module example is not installed");
        if (!isEnabled(call, example_id)) throw HttpReject(503, "Module example is disabled");
        return handler(call);
    };
}

void addExample(Area& area, const std::shared_ptr<ModuleHost>& host) {
    area.route("GET", "/api/example/hello", Guard::open(), gated(host, [](HttpCall&) {
        return privateJson(Json::object({{"moduleId", example_id}, {"message", "Hello from example module (via SDK)"}}));
    }));
    area.route("GET", "/api/example/hello/me", Guard::open(), gated(host, [](HttpCall& call) {
        const auto id = call.request.headers.combined("x-user-id").value_or("");
        if (id.empty()) throw HttpReject(400, "missing x-user-id (test header)");
        const auto user = call.services.users->find(id);
        return privateJson(Json::object({{"moduleId", example_id},
                                         {"greeting", "Hello, " + user.name + " (role: " + user.role + ")"}}));
    }));
    // The gate covers the whole prefix, so an unknown address below it is refused the same way first.
    for (const char* method : {"GET", "POST", "PUT", "PATCH", "DELETE"})
        area.route(method, "/api/example/{rest:*}", Guard::open(), gated(host, [](HttpCall&) {
            return portus::text("404 Not Found", 404);
        }));

    area.command("example", "ping", [host](Call& call, const Json&) {
        // Node drops the command when the module is uninstalled.
        if (!host->has(example_id)) throw WriteError("Unknown module: example");
        if (!isEnabled(call, example_id)) throw WriteError("Module example is disabled");
        const auto& id = call.principal.id;
        call.services.activity->write(id, "", "example.ping", "pinged by " + call.services.users->find(id).name);
        return Json::object({{"pong", true}, {"userId", id}, {"moduleId", example_id}, {"ts", portus::now_ms()}});
    });
}
}

void addModuleHost(Area& area) {
    const auto host = std::make_shared<ModuleHost>();
    area.route("GET", "/api/admin/modules", Guard::user(), [host](HttpCall& call) { return listModules(call, *host); });
    // No bundled module has a frontend entry point.
    area.route("GET", "/api/admin/modules/manifests", Guard::user(), [](HttpCall&) {
        return privateJson(Json::object({{"manifests", Json::array()}}));
    });
    area.route("POST", "/api/admin/modules/install-package", Guard::open(), installPackage);
    area.route("POST", "/api/admin/modules/{id}/enable", Guard::user(), [host](HttpCall& call) { return switchModule(call, *host, true); });
    area.route("POST", "/api/admin/modules/{id}/disable", Guard::user(), [host](HttpCall& call) { return switchModule(call, *host, false); });
    area.route("POST", "/api/admin/modules/{id}/uninstall", Guard::user(), [host](HttpCall& call) {
        const auto id = installedModule(call, *host);
        host->loaded = false;
        return privateJson(Json::object({{"ok", true}, {"moduleId", id}, {"uninstalled", true}}));
    });
    addExample(area, host);
}
}
