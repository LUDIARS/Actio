#include "operations.hpp"
#include <cstdio>
#include "actio/pm_operations.hpp"
#include "evidence.hpp"
#include "merge.hpp"
#include "portus/id.hpp"
#include "portus/util.hpp"
#include "reminders.hpp"
#include "sync.hpp"
#include "sync_store.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:5b2a4021 */
#include "contracts/pm_project_deleted_contract.hpp" /* augur-inject:contract-predicate:789ec80d */

namespace actio::pm {
namespace {
using portus::Json;

void warn(const std::string& message, const char* reason) { std::fprintf(stderr, "[pm] %s: %s\n", message.c_str(), reason); }

// Read again under the lock: the project may have been deleted since the caller found it.
Project lockedProject(Database& database, const std::string& id) {
    auto project = findProject(database.connection(), Database::deadline(), id);
    if (!project) throw WriteError("Project not found", 404);
    return std::move(*project);
}

std::string count(const Json& result, std::string_view field) { return result.at(field).dump(); }
}

bool delegatedToNode(const Services& services) { return !services.setting("ACTIO_PM_NODE_PORT").empty(); }

Json Operations::synchronize(Services& services, const std::string& id) {
    const auto hold = lock_.tryAcquire(id);
    if (!hold) throw WriteError("プロジェクト " + id + " は同期中です", 409);
    Database database(services);
    const auto project = lockedProject(database, id);
    PostgresSyncStore store(database);
    return syncProject(project, {store,
        [&](const Project& target) {
            database.release();
            auto external = fetchExternalTasks(target, services);
            store.saveMilestones(target.id, external.milestones);
            return std::move(external.tasks);
        },
        [&](const Project& target, const Json& task) {
            database.release();
            return writeBack(target, task, services);
        },
        [&](std::span<const Notification> news) { enqueue(database, news); },
        [&](const Project& target, std::vector<std::string> tasks) { reviewLater(services, target, std::move(tasks)); },
        [] { return portus::iso_time(portus::now_ms()); },
        [] { return portus::uuidv4(); }});
}

void Operations::remove(Services& services, const std::string& id) {
    // Held through the deletion, so a sync cannot start and recreate rows below a deleted project.
    const auto hold = lock_.tryAcquire(id);
    if (!hold) throw WriteError("同期中のため削除できません", 409);
    Database database(services);
    deleteProject(database.connection(), Database::deadline(), lockedProject(database, id).id);
}

Json syncAnswer(Operations& operations, Services& services, const Project& project, std::string_view user) {
    auto result = operations.synchronize(services, project.id);
    services.activity->write(user, "", "PM同期実行",
        "「" + project.name + "」: +" + count(result, "created") + " ~" + count(result, "updated"));
    const auto syncedAt = result.at("errors").items().empty() ? result.at("finishedAt") : project.lastSyncedAt;
    return Json::object({{"result", std::move(result)}, {"lastSyncedAt", syncedAt}});
}

Json deleteAnswer(Operations& operations, Services& services, const Project& project, std::string_view user) { return ::augur::invoke_observed(::augur::ContractSpec{"C-177", "37500a27", "areas/pm/operations.cpp:70"}, actio::contracts::pm_project_deleted, [&]() -> Json { /* augur-inject:contract-wrap:37500a27 */
    operations.remove(services, project.id);
    services.activity->write(user, "", "PMプロジェクト削除", "「" + project.name + "」");
    return Json::object({{"deleted", project.id}});
}, operations, services, project, user); /* augur-inject:contract-end:37500a27 */ }

Json statusAnswer(const Operations& operations, const Project& project) {
    const auto* status = operations.running(project.id) ? "syncing"
        : project.lastSyncResult.at("errors").items().empty() ? "idle" : "error";
    return Json::object({{"projectId", project.id}, {"lastSyncedAt", project.lastSyncedAt}, {"status", status},
                         {"lastResult", project.lastSyncResult}});
}

Json askNode(const Services& services, const char* method, std::string_view project, std::string_view suffix) {
    // The listener's own port is refused at startup by main.cpp.
    const auto origin = "http://127.0.0.1:" + services.setting("ACTIO_PM_NODE_PORT");
    portus::FetchRequest request;
    request.method = method;
    request.timeout_ms = 120'000;
    request.headers.emplace_back("Accept", "application/json");
    Json body;
    int status = 0;
    try {
        const auto response = services.fetch(origin + "/api/pm/projects/" + portus::percent_encode_component(std::string(project))
            + std::string(suffix), request);
        status = response.status;
        body = Json::parse(response.body);
    } catch (const std::exception&) {
        // The request may still be running on Node, so it is never repeated.
        throw WriteError("PM operation service unavailable", 503);
    }
    if (status != 200) throw WriteError(body.at("error").is_string() ? body.at("error").as_string() : "Invalid PM operation response", 502);
    return body;
}

void runCycle(Operations& operations, Services& services, std::int64_t now) {
    Database database(services);
    const auto projects = listProjects(database.connection(), Database::deadline());
    database.release();
    const bool delegated = delegatedToNode(services);
    for (const auto& project : projects) {
        if (services.stopping()) return;
        if (!delegated && !operations.running(project.id) && syncDue(project, now)) {
            try {
                const auto result = operations.synchronize(services, project.id);
                for (const auto& error : result.at("errors").items())
                    warn("同期でエラー (" + project.id + ")", error.as_string().c_str());
            } catch (const WriteError& error) {
                // Deleted since the list was read. Nothing is left to remind of either.
                if (error.status == 404) continue;
                warn("同期を実行できませんでした (" + project.id + ")", error.what());
            } catch (const portus::FetchCancelled&) {
                return;
            } catch (const std::exception& error) {
                warn("同期を実行できませんでした (" + project.id + ")", error.what());
            }
        }
        try {
            const auto news = projectReminders(project, now, [&] {
                return listTasks(database.connection(), Database::deadline(), project.id);
            });
            enqueue(database, news);
        } catch (const std::exception& error) {
            warn("リマインダーを処理できませんでした (" + project.id + ")", error.what());
        }
        database.release();
    }

    if (services.stopping() || !mergeConfigured(services)) return;
    const auto waiting = database.query(R"sql(
        SELECT id FROM pm_conflicts WHERE status = 'pending' AND resolution = 'claude_merge'
        ORDER BY created_at_text COLLATE "C" LIMIT 1
        )sql", {}, 1);
    for (const auto& row : waiting) {
        const auto& id = row.at(0).value();
        try {
            autoMerge(database, id);
        } catch (const portus::FetchCancelled&) {
            return;
        } catch (const std::exception& error) {
            warn("LLM マージを人間の解決待ちに戻しました (" + id + ")", error.what());
        }
    }
}
}
