// Domain: administration
// Application settings kept in app_settings: /api/settings, the export, and the admin WebSocket commands.
#include <algorithm>
#include <stdexcept>
#include "actio/log.hpp"
#include "input.hpp"
#include "all_rows.hpp"
#include "portus/postgres_transaction.hpp"
#include "portus/util.hpp"
#include "routes.hpp"
#include "table_json.hpp"
#include "write_input.hpp"

namespace actio::platform {
namespace {
using portus::Json;
using Entries = std::vector<std::pair<std::string, Json>>;

// A row may hold documents, and one result is 16 MiB at most.
constexpr std::size_t export_batch = documentRows;

Json currentSettings(Call& call) {
    auto settings = Json::object({{"session.refreshTokenDays", "30"}, {"session.accessTokenMinutes", "60"},
                                  {"app.name", "Actio"}});
    const auto rows = readAllRows(call.db(), call.deadline, "SELECT key, value FROM app_settings", {});
    for (const auto& row : rows) settings.set(row.at(0).value(), row.at(1).value());
    return settings;
}

// Values that are not strings are skipped without a word, as in Node.
void saveSettings(Call& call, const Entries& entries) {
    portus::run_postgres_transaction(call.db(), call.deadline, {}, [&](portus::PostgresTransaction& transaction) {
        for (const auto& [key, value] : entries) {
            if (!value.is_string()) continue;
            transaction.connection().query({
                "INSERT INTO app_settings (key, value, updated_at) "
                "VALUES ($1, $2, statement_timestamp() AT TIME ZONE 'UTC') "
                "ON CONFLICT (key) DO UPDATE SET value = EXCLUDED.value, updated_at = EXCLUDED.updated_at",
                {key, value.as_string()}, 1}, call.deadline);
        }
    });
}

void logSettings(Call& call, std::string_view name, const Entries& entries) {
    std::string keys;
    for (const auto& entry : entries) keys += (keys.empty() ? "" : ", ") + entry.first;
    call.services.activity->write(call.principal.id, name, "アプリ設定更新", "アプリ設定が更新されました（" + keys + "）");
}

Json saved(Json settings) {
    return Json::object({{"settings", std::move(settings)}, {"message", "設定を保存しました"}});
}

// Node wraps each settings route in its own catch, so even broken JSON ends as this 500.
template<class Work>
portus::Reply orFailure(const char* message, Work&& work) {
    try {
        return work();
    } catch (const HttpReject&) {
        throw;
    } catch (const std::exception& error) {
        logError(std::string("[settings] ") + message + ": " + error.what());
        return privateJson(Json::object({{"error", message}}), 500);
    }
}

portus::Reply updateSettings(HttpCall& call) {
    return orFailure("設定の保存に失敗しました", [&] {
        const auto body = Json::parse(call.request.body);
        if (body.is_null()) throw std::invalid_argument("the body is null");
        if (!isObjectLike(body.at("settings"))) throw HttpReject(400, "settings オブジェクトが必要です");
        const auto entries = entriesOf(body.at("settings"));
        saveSettings(call, entries);
        auto settings = currentSettings(call);
        // Node logs users.name here, a column nobody may read. It is empty for every current user (design N1).
        logSettings(call, "Unknown", entries);
        return privateJson(saved(std::move(settings)));
    });
}

portus::Reply exportDatabase(HttpCall& call) {
    return orFailure("DBエクスポートに失敗しました", [&] {
        const auto now = portus::iso_time(portus::now_ms());
        auto tables = Json::object();
        auto& db = call.db();
        const auto names = db.query({"SELECT table_name FROM information_schema.tables "
            "WHERE table_schema = 'public' ORDER BY table_name", {}, portus::db_max_rows}, call.deadline);
        for (const auto& row : names) {
            const auto name = row.at(0).value();
            if (!isTableName(name)) continue;
            // A cursor keeps one table's order and stays below the per-query row limit.
            tables.set(name, portus::run_postgres_transaction(db, call.deadline, {}, [&](portus::PostgresTransaction& transaction) {
                auto& connection = transaction.connection();
                connection.query({"DECLARE actio_export NO SCROLL CURSOR FOR SELECT * FROM \"" + name + '"', {}, 1}, call.deadline);
                const auto fetch = "FETCH " + std::to_string(export_batch) + " FROM actio_export";
                Json::Array rows;
                for (;;) {
                    const auto batch = tableRows(connection.command({fetch, {}, export_batch}, call.deadline));
                    rows.insert(rows.end(), batch.items().begin(), batch.items().end());
                    if (batch.items().size() < export_batch) break;
                }
                return Json(std::move(rows));
            }));
        }
        const auto document = Json::object({{"exportedAt", now}, {"dialect", "postgres"}, {"tables", std::move(tables)}});
        return portus::Reply(200, prettyJson(document), {
            {"Content-Type", "application/json"}, {"Cache-Control", "no-store"},
            {"Content-Disposition", "attachment; filename=\"actio-export-" + now.substr(0, 10) + ".json\""}});
    });
}

Json updateSettingsCommand(Call& call, const Json& payload) {
    if (!isObjectLike(payload.at("settings"))) throw WriteError("settings オブジェクトが必要です");
    const auto caller = call.services.users->find(call.principal.id);
    if (caller.role != "admin") throw WriteError("管理者権限が必要です");
    const auto entries = entriesOf(payload.at("settings"));
    saveSettings(call, entries);
    auto settings = currentSettings(call);
    logSettings(call, caller.name.empty() ? "Unknown" : caller.name, entries);
    return saved(std::move(settings));
}
}

void addAppSettings(Area& area) {
    const auto admin = Guard::hasRole("admin");
    area.route("GET", "/api/settings", admin, [](HttpCall& call) {
        return orFailure("設定の取得に失敗しました", [&] {
            return privateJson(Json::object({{"settings", currentSettings(call)}}));
        });
    });
    area.route("PUT", "/api/settings", admin, updateSettings);
    area.route("GET", "/api/settings/export", admin, exportDatabase, {.timeout = std::chrono::seconds(60)});

    area.command("admin", "update_settings", updateSettingsCommand);
    area.command("admin", "update_user_role", [](Call&, const Json&) -> Json {
        throw WriteError("Role management has moved to Cernere. Use the Cernere admin UI to change user roles.");
    });
}

void addActivityRoute(Area& area) {
    area.route("GET", "/api/admin/activity-logs", Guard::hasRole("admin"), [](HttpCall& call) {
        const auto text = queryValue(call, "limit");
        // `parseInt(limit) || 50`, then 1 to 200.
        const auto parsed = parseLeadingInteger(text).value_or(0);
        const auto limit = parsed == 0 ? 50.0 : std::min(200.0, std::max(1.0, parsed));
        return privateJson(Json::object({{"logs", call.services.activity->recent(static_cast<std::size_t>(limit))}}));
    });
}
}
