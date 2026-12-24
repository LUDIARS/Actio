// Domain: administration
// Addresses that describe the service: /, readiness, the Corpus manifest, first-time setup and task plugins.
#include <atomic>
#include <stdexcept>
#include "actio/log.hpp"
#include "corpus_manifest.hpp"
#include "portus/util.hpp"
#include "rate_limit.hpp"
#include "routes.hpp"

namespace actio::platform {
namespace {
using portus::Json;
using portus::Reply;

Json serviceInfo() {
    return Json::object({
        {"name", "Actio"},
        {"description", "プラグインベースのタスク (Task) 管理プラットフォーム"},
        // Node writes this constant, not the running version.
        {"version", "1.0.0"},
        {"core", Json::object({
            {"auth", "認証 - /api/auth"},
            {"profile", "プロフィール & プロジェクトロール - /api/profile"},
            {"groups", "グループ管理 - /api/groups"},
            {"tasks", "タスク (解決すべき現在の事象) - /api/tasks"}})},
        {"modules", Json::object({
            {"pm", "プロジェクト管理 — GitHub/Notion タスク同期・分析 - /api/pm"},
            {"webhooks", "Webhook・リマインド通知 - /api/webhooks"},
            {"externalApi", "外部API連携 - /api/external"}})},
        {"taskPlugins", Json::array()}});
}

// The database is the only dependency that can degrade the service. Redis is not used (design N10).
// Anyone may read this answer, so the reason of a failure goes to the log, once until the database answers again.
Reply readiness(HttpCall& call, const std::function<Json()>& live, std::atomic<bool>& failing) {
    auto health = live();
    // The process answers, whatever its database does (RULE_SRE §2.1). The status code tells the two apart.
    health.set("ok", true);
    health.set("db_dialect", "postgres");
    try {
        // Not call.db(): a probe must not write the owner's row.
        if (!call.services.pool) throw portus::DbDisconnected("database is not configured");
        call.services.pool->acquire(call.deadline)->query({"SELECT 1 AS ok", {}, 1}, call.deadline);
        health.set("db_status", "connected");
        failing = false;
    } catch (const std::exception& error) {
        health.set("status", "degraded");
        health.set("db_status", "disconnected");
        if (!failing.exchange(true)) logWarn(std::string("[health] the database does not answer: ") + error.what());
    }
    health.set("redis_status", "not_configured");
    return privateJson(health, health.at("status") == Json("ok") ? 200 : 503);
}

// Counts the request, runs the handler and reports the remaining quota on whatever it answers.
HttpHandler limited(std::shared_ptr<RateLimit> limit, HttpHandler handler) {
    return [limit = std::move(limit), handler = std::move(handler)](HttpCall& call) {
        if (call.services.setting("NODE_ENV") == "test") return handler(call);
        const auto verdict = limit->count(rateLimitCaller(call.request.headers), portus::now_ms());
        auto reply = verdict.allowed ? handler(call)
            : privateJson(Json::object({{"error", "Too many requests. Please try again later."}}), 429);
        if (!verdict.allowed) reply.headers.emplace_back("Retry-After", std::to_string(verdict.retryAfterSeconds));
        reply.headers.emplace_back("X-RateLimit-Limit", std::to_string(limit->max()));
        reply.headers.emplace_back("X-RateLimit-Remaining", std::to_string(verdict.remaining));
        return reply;
    };
}

void addSetupRoutes(Area& area) {
    const auto limit = std::make_shared<RateLimit>(5, std::chrono::minutes(15));
    area.route("GET", "/api/setup/status", Guard::open(), limited(limit, [](HttpCall&) {
        // The SSM provider does not exist here, so the provider is always the environment.
        return privateJson(Json::object({{"needsSetup", false}, {"infisicalConfigured", false}, {"ssmConfigured", false},
                                         {"providerType", "env"}, {"setupSkipped", false},
                                         {"configurationMode", "excubitor"}}));
    }));
    for (const char* method : {"GET", "POST", "PUT", "PATCH", "DELETE"})
        area.route(method, "/api/setup/{rest:*}", Guard::open(), limited(limit, [](HttpCall&) {
            return privateJson(Json::object({{"error",
                "設定は暗号化configとExcubitorで管理してください。旧セットアップAPIは廃止しました。"}}), 410);
        }));
}
}

void addInfoRoutes(Area& area) {
    // The version is known only to the liveness route main.cpp's assembly registers, so readiness asks it.
    const auto live = std::make_shared<portus::Handler>();
    area.configure([live](portus::HttpServerOptions& options) {
        for (const auto& route : options.routes) {
            if (route.method == "GET" && route.path == "/api/health/live") *live = route.handler;
        }
        if (!*live) throw std::logic_error("the liveness route is missing");
    });
    const auto failing = std::make_shared<std::atomic<bool>>(false);
    for (const char* path : {"/api/ready", "/api/health"})
        area.route("GET", path, Guard::open(), [live, failing](HttpCall& call) {
            return readiness(call, [&] { return Json::parse((*live)(call.request).body); }, *failing);
        });

    area.route("GET", "/", Guard::open(), [info = serviceInfo()](HttpCall&) { return privateJson(info); });
    area.route("GET", "/.well-known/corpus-service.json", Guard::open(),
               [manifest = Json::parse(corpus_manifest)](HttpCall&) { return privateJson(manifest); });
    // No module registers a task plugin in this repository.
    area.route("GET", "/api/tasks/plugins", Guard::user(), [](HttpCall&) {
        return privateJson(Json::object({{"plugins", Json::array()}}));
    });
    addSetupRoutes(area);
}
}
