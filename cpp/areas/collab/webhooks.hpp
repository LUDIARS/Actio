#pragma once
// Outgoing webhook endpoints (modules/notification/channels/webhook/routes.ts). The secret leaves this file only in
// the results of createWebhook and rotateWebhookSecret.
#include <string_view>
#include "portus/json.hpp"
#include "session.hpp"

namespace actio::collab {
portus::Json createWebhook(Session db, std::string_view user, const portus::Json& input);
// 404 "Webhook not found" for an absent endpoint, then 403 for another user's unless admin. An endpoint never changes
// hands, so the check needs no lock.
void requireWebhook(Session db, std::string_view user, std::string_view role, std::string_view id);
portus::Json updateWebhook(Session db, std::string_view id, const portus::Json& input);
void deleteWebhook(Session db, std::string_view id);
portus::Json rotateWebhookSecret(Session db, std::string_view id);
// The endpoint's delivery attempts, oldest first.
portus::Json listWebhookLogs(Session db, std::string_view id);
}
