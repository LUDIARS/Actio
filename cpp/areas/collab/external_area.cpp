// The rest of /api/external: key management for signed-in users, the reference, and the reminders and tasks scopes.
// Calendar and schedules are in cpp/src/http/external_routes.cpp.
#include "external_area.hpp"
#include "api_client_auth.hpp"
#include "api_clients.hpp"
#include "external_docs.hpp"
#include "external_tasks.hpp"
#include "preferences.hpp"
#include "support.hpp"
#include "write_input.hpp"

namespace actio::collab {
namespace {
using portus::Json;

constexpr const char* secret_warning = "clientSecret は今回のレスポンスでのみ表示されます。安全に保管してください。";

// The key's owner. The one place to change when actio/access/guards.hpp brings requireApiClient.
std::string requireApiUser(HttpCall& call, std::string_view scope) {
    const auto credentials = readApiCredentials(call.request.headers);
    if (!credentials) throw HttpReject(401, missingCredentialsBody());
    try {
        return authenticateApiClient(call.db(), call.deadline, *credentials, scope);
    } catch (const ApiAuthError& refused) {
        throw HttpReject(refused.status, refused.body);
    }
}

void record(HttpCall& call, std::string_view action, const std::string& detail) {
    call.services.activity->write(call.principal.id, unknown_name, action, detail);
}

portus::Reply createClient(HttpCall& call) {
    const auto client = createApiClient(session(call), call.principal.id, call.body());
    record(call, "APIクライアント作成", "APIクライアント「" + client.at("name").as_string() + "」が作成されました");
    return privateJson(Json::object({{"client", client}, {"warning", secret_warning}}), 201);
}

portus::Reply regenerateClient(HttpCall& call) {
    const auto client = regenerateApiClient(session(call), call.principal.id, call.param("id"));
    record(call, "APIキー再発行", "APIクライアント「" + client.at("name").as_string() + "」のキーが再発行されました");
    return privateJson(Json::object({{"client", client}, {"warning", secret_warning}}));
}

portus::Reply updateClient(HttpCall& call) {
    const auto id = call.param("id");
    requireApiClientOwner(session(call), call.principal.id, id);
    return privateJson(Json::object({{"client", updateApiClient(session(call), call.principal.id, id, call.body())}}));
}

portus::Reply deleteClient(HttpCall& call) {
    const auto name = deleteApiClient(session(call), call.principal.id, call.param("id"));
    record(call, "APIクライアント削除", "APIクライアント「" + name + "」が削除されました");
    return privateJson(Json::object({{"message", "API client deleted"}}));
}

portus::Reply savePreferences(HttpCall& call) {
    const auto user = requireApiUser(call, "reminders");
    if (!truthy(call.body().at("channel"))) throw WriteError("channel is required");
    const auto saved = inTransaction(call, [&](Session db) { return savePreference(db, user, call.body()); });
    return privateJson(Json::object({{"preference", saved.row}}), saved.created ? 201 : 200);
}

portus::Reply updateTask(HttpCall& call) {
    requireApiUser(call, "tasks");
    const auto change = inTransaction(call, [&](Session db) {
        return updateProjectTask(db, call.param("id"), [&]() -> const Json& { return call.body(); });
    });
    // Node also sends a status change to Concordia here (recordCcLedgerEvent with origin "system"). That call
    // follows once area 05 provides actio/team/ledger.hpp; change.before is kept for it.
    return privateJson(Json::object({{"task", change.after}}));
}

// A GET that answers {key: read(session, user)} for one scope.
void addRead(Area& area, const std::string& path, std::string scope, std::string key,
             std::function<Json(Session, std::string_view)> read) {
    area.route("GET", path, Guard::open(), [=](HttpCall& call) {
        const auto user = requireApiUser(call, scope);
        return privateJson(Json::object({{key, read(session(call), user)}}));
    });
}
}

void addApiClientRoutes(Area& area) {
    const std::string base = "/api/external/clients";
    area.route("GET", base, Guard::user(), [](HttpCall& call) {
        return privateJson(Json::object({{"clients", listApiClients(session(call), call.principal.id)}}));
    });
    area.route("POST", base, Guard::user(), createClient);
    area.route("POST", base + "/{id}/regenerate", Guard::user(), regenerateClient);
    area.route("PUT", base + "/{id}", Guard::user(), updateClient);
    area.route("DELETE", base + "/{id}", Guard::user(), deleteClient);
}

void addExternalRoutes(Area& area) {
    area.route("GET", "/api/external/docs", Guard::open(), [](HttpCall&) { return portus::json(externalDocs()); });

    const std::string reminders = "/api/external/reminders";
    addRead(area, reminders + "/preferences", "reminders", "preferences",
            [](Session db, std::string_view user) { return listPreferences(db, user, true); });
    addRead(area, reminders + "/notifications", "reminders", "notifications", listNotifications);
    addRead(area, reminders + "/webhooks", "reminders", "webhooks", listWebhooks);
    area.route("PUT", reminders + "/preferences", Guard::open(), savePreferences);

    const std::string tasks = "/api/external/tasks";
    area.route("GET", tasks, Guard::open(), [](HttpCall& call) {
        requireApiUser(call, "tasks");
        const auto& project = call.request.query.at("project");
        if (!validString(project) || project.as_string().empty()) throw WriteError("project is required");
        return privateJson(Json::object({{"tasks", listProjectTasks(session(call), project.as_string())}}));
    });
    area.route("GET", tasks + "/{id}", Guard::open(), [](HttpCall& call) {
        requireApiUser(call, "tasks");
        return privateJson(Json::object({{"task", readProjectTask(session(call), call.param("id"))}}));
    });
    area.route("POST", tasks, Guard::open(), [](HttpCall& call) {
        requireApiUser(call, "tasks");
        return privateJson(Json::object({{"task", createProjectTask(session(call), call.body())}}), 201);
    });
    area.route("PUT", tasks + "/{id}", Guard::open(), updateTask);
}
}
