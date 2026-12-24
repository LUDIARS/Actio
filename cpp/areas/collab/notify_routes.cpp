// Domain: notification-delivery
// Notification management. Webhook routes answer an anonymous caller with 401, the others with 400.
#include "notify_routes.hpp"
#include "actio/access/guards.hpp"
#include "preferences.hpp"
#include "support.hpp"
#include "templates.hpp"
#include "webhooks.hpp"

namespace actio::collab {
namespace {
using portus::Json;

portus::Reply message(const char* text) { return privateJson(Json::object({{"message", text}})); }

portus::Reply retired(const char* error) { return privateJson(Json::object({{"error", error}}), 501); }

void record(HttpCall& call, std::string_view action, const std::string& detail) {
    call.services.activity->write(call.principal.id, unknown_name, action, detail);
}

portus::Reply readPreferences(HttpCall& call) {
    const auto& user = requireUser(call, 400);
    return privateJson(Json::object({{"userId", user}, {"preferences", listPreferences(session(call), user, false)}}));
}

portus::Reply savePreferences(HttpCall& call) {
    const auto& user = requireUser(call, 400);
    const auto& input = call.body();
    const auto saved = inTransaction(call, [&](Session db) { return savePreference(db, user, input); });
    const auto channel = "通知チャネル「" + input.at("channel").as_string() + "」の設定が";
    if (saved.created) record(call, "通知設定作成", channel + "追加されました");
    else record(call, "通知設定更新", channel + "更新されました");
    return privateJson(saved.row, saved.created ? 201 : 200);
}

portus::Reply history(HttpCall& call) {
    const auto& user = requireUser(call, 400);
    return privateJson(Json::object({{"notifications", listNotifications(session(call), user)}}));
}

portus::Reply readNotification(HttpCall& call) {
    const auto& user = requireUser(call, 400);
    inTransaction(call, [&](Session db) { markNotificationRead(db, user, call.principal.role, call.param("id")); });
    return message("Marked as read");
}

portus::Reply removeNotification(HttpCall& call) {
    const auto& user = requireUser(call, 400);
    const auto title = inTransaction(call, [&](Session db) {
        return deleteNotification(db, user, call.principal.role, call.param("id"));
    });
    record(call, "通知削除", "通知「" + title + "」を削除しました");
    return message("Notification deleted");
}

portus::Reply addTemplate(HttpCall& call) {
    const auto& user = requireUser(call, 400);
    const auto created = createTemplate(session(call), user, call.body());
    record(call, "テンプレート作成", "通知テンプレート「" + created.at("event").as_string() + "」を作成しました");
    return privateJson(Json::object({{"template", created}}), 201);
}

// The ID from the path of a template the caller may change: their own, or any for the local owner and administrators.
std::string editableTemplate(HttpCall& call) {
    const auto& user = requireUser(call, 400);
    auto id = call.param("id");
    const auto found = readTemplate(session(call), id);
    if (found.at("createdBy") != Json(user) && !access::localOwnerOrAdmin(call)) throw HttpReject(403, "Forbidden");
    return id;
}

portus::Reply changeTemplate(HttpCall& call) {
    const auto id = editableTemplate(call);
    const auto updated = updateTemplate(session(call), id, call.body());
    record(call, "テンプレート更新", "通知テンプレート「" + updated.at("event").as_string() + "」を更新しました");
    return privateJson(Json::object({{"template", updated}}));
}

portus::Reply removeTemplate(HttpCall& call) {
    const auto event = deleteTemplate(session(call), editableTemplate(call));
    record(call, "テンプレート削除", "通知テンプレート「" + event + "」を削除しました");
    return message("Template deleted");
}

// The signed-in caller's endpoint ID from the path.
std::string ownWebhook(HttpCall& call) {
    const auto& user = requireUser(call);
    auto id = call.param("id");
    requireWebhook(session(call), user, call.principal.role, id);
    return id;
}

portus::Reply addWebhook(HttpCall& call) {
    const auto& input = call.body();
    return privateJson(createWebhook(session(call), requireUser(call), input), 201);
}

portus::Reply showWebhooks(HttpCall& call) {
    return privateJson(Json::object({{"webhooks", listWebhooks(session(call), requireUser(call))}}));
}

portus::Reply changeWebhook(HttpCall& call) {
    const auto& input = call.body();
    const auto id = ownWebhook(call);
    return privateJson(updateWebhook(session(call), id, input));
}

portus::Reply removeWebhook(HttpCall& call) {
    deleteWebhook(session(call), ownWebhook(call));
    return message("Webhook deleted");
}

portus::Reply rotateSecret(HttpCall& call) {
    return privateJson(rotateWebhookSecret(session(call), ownWebhook(call)));
}

portus::Reply showLogs(HttpCall& call) {
    return privateJson(Json::object({{"logs", listWebhookLogs(session(call), ownWebhook(call))}}));
}

void mount(Area& area, const std::string& root) {
    // Each handler checks the caller itself, because Node's answers differ from the guards'.
    const auto add = [&](const char* method, const char* path, HttpHandler handler) {
        area.route(method, root + path, Guard::open(), std::move(handler));
    };
    add("GET", "/notifications/preferences", readPreferences);
    add("PUT", "/notifications/preferences", savePreferences);
    add("GET", "/notifications/history", history);
    add("POST", "/notifications/{id}/read", readNotification);
    add("DELETE", "/notifications/{id}", removeNotification);

    add("GET", "/templates", [](HttpCall& call) {
        requireUser(call, 400);
        return privateJson(Json::object({{"templates", listTemplates(session(call))}}));
    });
    add("GET", "/templates/{id}", [](HttpCall& call) {
        requireUser(call, 400);
        return privateJson(Json::object({{"template", readTemplate(session(call), call.param("id"))}}));
    });
    add("POST", "/templates", addTemplate);
    add("PUT", "/templates/{id}", changeTemplate);
    add("DELETE", "/templates/{id}", removeTemplate);
    add("POST", "/templates/preview", [](HttpCall& call) {
        requireUser(call, 400);
        const auto& input = call.body();
        return privateJson(Json::object({{"rendered", previewTemplate(session(call), input)}}));
    });
    add("POST", "/test-send", [](HttpCall&) { return retired("test-send is no longer supported."); });

    add("POST", "/webhooks", addWebhook);
    add("GET", "/webhooks", showWebhooks);
    add("PUT", "/webhooks/{id}", changeWebhook);
    add("DELETE", "/webhooks/{id}", removeWebhook);
    add("POST", "/webhooks/{id}/test", [](HttpCall&) { return retired("Webhook test send is no longer supported."); });
    add("POST", "/webhooks/{id}/rotate-secret", rotateSecret);
    add("GET", "/webhooks/{id}/logs", showLogs);
}
}

void addNotifyRoutes(Area& area) {
    mount(area, "/api/m5");
    mount(area, "/api/webhooks");
}
}
