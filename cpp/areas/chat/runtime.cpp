// Domain: external-modules
#include "runtime.hpp"
#include <chrono>
#include "actio/log.hpp"
#include "actio/sprint/gates.hpp"
#include "portus/util.hpp"
#include "text.hpp"

namespace actio::chat {
namespace {
using portus::Json;
constexpr std::int64_t lease_ms = 300'000;

void warn(const char* message) { logWarn(std::string("[chat] ") + message); }

// A fixed sentence, because an exception may hold an address or a private message.
void recordFailure(Records& records, const Json& connection, bool refused, std::int64_t now) {
    warn("接続処理を完了できませんでした。チームのチャット設定を確認してください");
    const auto& team = textAt(connection, "teamId");
    const auto& platform = textAt(connection, "platform");
    const auto prior = records.get(team, "health", platform);
    records.save(team, "health", platform, Json::object({{"error", "接続・権限・配送を確認してください。処理は未完了です"},
        {"visibilityBlocked", truthy(prior.at("visibilityBlocked")) || refused}, {"at", portus::iso_time(now)}}), now);
}

void runConnection(Services& services, Records& records, const Json& connection, const RuntimeHooks& hooks,
                   const OwnsLease& ownsLease) {
    try {
        const auto providers = hooks.providers(services, connection);
        runChatConnection({records, connection, *providers.transport, *providers.reviewer, hooks.phases,
            withoutSlash(requiredSetting(services, "FRONTEND_URL")), Remote{services.fetch, {}}, hooks.now, ownsLease});
        const auto now = hooks.now();
        records.save(textAt(connection, "teamId"), "health", textAt(connection, "platform"),
                     Json::object({{"error", nullptr}, {"at", portus::iso_time(now)}}), now);
    } catch (const ChatError& error) {
        if (services.stopping()) return;
        recordFailure(records, connection, error.status == 400 || error.status == 403, hooks.now());
    } catch (const std::exception&) {
        // Cut off by the stop, which says nothing about the connection. The next start tries again.
        if (services.stopping()) return;
        recordFailure(records, connection, false, hooks.now());
    }
}
}

RuntimeHooks runtimeHooks(Services& services) {
    RuntimeHooks hooks;
    hooks.providers = [](const Services& all, const Json& connection) { return chatProviders(all, connection, {}); };
    hooks.now = portus::now_ms;
    hooks.phases.candidates = [&services](const std::string& team) {
        return Records(services).transaction("scan", [&](Tx& tx) {
            std::vector<std::string> result;
            for (const auto& row : tx.queryAll("SELECT id FROM sprints WHERE status <> 'closed' AND team_id=$1 AND NOT EXISTS "
                    "(SELECT 1 FROM autonomous_sprint_runs r WHERE r.team_id=sprints.team_id AND r.sprint_id=sprints.id) "
                    "ORDER BY id", {team})) result.push_back(row.at(0).value());
            return result;
        });
    };
#if ACTIO_HAS_TERPSICHORE
    // Reading a phase may move it on, so each read is a call of its own, outside every other transaction.
    hooks.phases.view = [&services](const std::string& team, const std::string& sprint) {
        Call call(services, Principal{}, std::chrono::steady_clock::now() + std::chrono::seconds(8));
        return sprint::gateView(call, team, sprint);
    };
#endif
    return hooks;
}

void runChatTick(Services& services, std::string_view owner, const RuntimeHooks& hooks) {
    Records records(services);
    // The stop comes first: once it is set every request is cut off, and claiming more work would leave it undecided.
    const OwnsLease ownsLease = [&] { return !services.stopping() && records.lease(owner, hooks.now(), lease_ms); };
    try {
        if (ownsLease()) {
            for (const auto& connection : records.connections()) {
                if (connection.at("enabled").as_bool() && ownsLease())
                    runConnection(services, records, connection, hooks, ownsLease);
            }
        }
    } catch (const std::exception&) {
        if (!services.stopping()) warn("チャット処理の保存領域を確認してください");
    }
    try {
        records.releaseLease(owner);
    } catch (const std::exception&) {
        warn("実行権の解放を確認できません。期限まで次の取得を待ちます");
    }
}
}
