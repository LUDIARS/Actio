// Domain: notification-delivery
#include "webhooks.hpp"
#include "portus/crypto.hpp"
#include "portus/id.hpp"
#include "preferences.hpp"
#include "support.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:a441db1e */
#include "contracts/create_webhook_contract.hpp" /* augur-inject:contract-predicate:e5ca0bae */

namespace actio::collab {
namespace {
using portus::Json;

[[noreturn]] void missingWebhook() { throw WriteError("Webhook not found", 404); }
std::string newSecret() { return portus::hex(portus::random_bytes(32)); }
}

Json createWebhook(Session db, std::string_view user, const Json& input) { return ::augur::invoke_observed(::augur::ContractSpec{"C-146", "1639218e", "areas/collab/webhooks.cpp:17"}, actio::contracts::create_webhook, [&]() -> Json { /* augur-inject:contract-wrap:1639218e */
    // A missing list takes the column's default; null is refused by the column.
    const auto* events = input.find("events");
    if (events && events->is_null()) throw WriteError("events must not be null");
    const auto secret = newSecret();
    const std::vector<std::optional<std::string>> values{
        portus::uuidv4(), columnText(input, "url"), events ? events->dump() : "[]", secret, std::string(user)};
    const auto sql = "INSERT INTO webhook_endpoints(id, url, events, secret, created_by, created_at) "
        "VALUES ($1, $2, $3::jsonb, $4, $5, " + std::string(sql_now) + ") RETURNING json_build_object('id', id, 'url', url, "
        "'events', events, 'isActive', is_active, 'createdAt', " + isoColumn("created_at") + ")";
    auto webhook = oneDocument(db.query(sql, bindAll(values)));
    webhook.set("secret", secret);
    return webhook;
}, db, user, input); /* augur-inject:contract-end:1639218e */ }

void requireWebhook(Session db, std::string_view user, std::string_view role, std::string_view id) {
    const auto rows = db.query("SELECT created_by FROM webhook_endpoints WHERE id = $1", {id});
    if (rows.empty()) missingWebhook();
    if (rows.front().at(0) != user && role != "admin") throw WriteError("Forbidden", 403);
}

Json updateWebhook(Session db, std::string_view id, const Json& input) {
    // Node also accepts platform, sendMethod, botToken and channelId, which its PostgreSQL schema drops.
    const auto& events = input.at("events");
    const std::vector<std::optional<std::string>> values{
        std::string(id), textField(input, "url"),
        events.is_null() ? std::nullopt : std::optional<std::string>(events.dump()), boolField(input, "isActive")};
    auto webhook = oneDocument(db.query(
        "UPDATE webhook_endpoints SET url = COALESCE($2, url), events = COALESCE($3::jsonb, events), "
        "is_active = COALESCE($4::boolean, is_active) WHERE id = $1 "
        "RETURNING json_build_object('id', id, 'url', url, 'events', events, 'isActive', is_active)", bindAll(values)));
    if (webhook.is_null()) missingWebhook();
    return webhook;
}

void deleteWebhook(Session db, std::string_view id) {
    if (db.query("DELETE FROM webhook_endpoints WHERE id = $1 RETURNING id", {id}).empty()) missingWebhook();
}

Json rotateWebhookSecret(Session db, std::string_view id) {
    const auto secret = newSecret();
    if (db.query("UPDATE webhook_endpoints SET secret = $2 WHERE id = $1 RETURNING id", {id, secret}).empty())
        missingWebhook();
    return Json::object({{"id", id}, {"secret", secret}, {"message", "Secret rotated successfully"}});
}

Json listWebhookLogs(Session db, std::string_view id) {
    return readList(db, {
        "json_build_object('id', id, 'webhookId', webhook_id, 'deliveryId', delivery_id, 'event', event, "
        "'statusCode', status_code, 'success', success, 'retryCount', retry_count, 'latencyMs', latency_ms, "
        "'createdAt', " + isoColumn("created_at") + ")",
        "webhook_delivery_logs WHERE webhook_id = $1", "created_at", "id", {std::string(id)}});
}
}
