// Domain: project-management
#include "sync.hpp"
#include <algorithm>
#include <set>
#include "pm_tracked_task.hpp"
#include "text.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:abc94b8b */
#include "contracts/pm_sync_project_contract.hpp" /* augur-inject:contract-predicate:c341ce92 */
#include "contracts/pm_conflict_plan_contract.hpp" /* augur-inject:contract-predicate:c2f636da */

namespace actio::pm {
namespace {
using portus::Json;
constexpr double forceExternalRatio = 0.7;

class ProjectSync {
public:
    ProjectSync(const Project& project, const SyncDeps& deps) : project_(project), deps_(deps) {}

    Json run() {
        const auto attemptedAt = deps_.now();
        bool pulled = false;
        try {
            const auto external = deps_.fetch(project_);
            pull(external);
            pulled = true;
            pushDirty();
        } catch (const portus::FetchCancelled&) {
            // Stopped half way. A stored attempt would hold the next start back for a whole interval, so only the news of
            // what is already written goes out.
            if (!news_.empty()) deps_.notify(news_);
            throw;
        } catch (const OutboundBusy&) {
            // The service was not asked, so this is no attempt either.
            if (!news_.empty()) deps_.notify(news_);
            throw;
        } catch (const std::exception& error) {
            errors_.push_back(error.what());
        }
        const auto finishedAt = deps_.now();
        auto result = Json::object({{"created", created_}, {"updated", updated_}, {"closed", closed_},
            {"unchanged", unchanged_}, {"conflicts", conflicts_}, {"errors", errors_},
            {"attemptedAt", attemptedAt}, {"finishedAt", finishedAt}});
        deps_.store.saveResult(project_.id, pulled ? &finishedAt : nullptr, result);
        if (pulled) deps_.store.invalidateAnalytics(project_.id);
        if (!news_.empty()) deps_.notify(news_);
        if (!reviewed_.empty()) deps_.reviewed(project_, std::move(reviewed_));
        return result;
    }

private:
    TaskRef ref(const Json& task, const Json& title) const { return {task.at("id").as_string(), project_.id, title.as_string()}; }

    void snapshot(const std::string& task, std::string_view type, const Json& base, const Json& next,
                  std::span<const std::string> fields, const Json& data) {
        auto changes = Json::object();
        for (const auto& field : fields)
            changes.set(field, Json::object({{"before", base.at(field)}, {"after", next.at(field)}}));
        deps_.store.createSnapshot(Json::object({{"id", deps_.newId()}, {"taskId", task}, {"changeType", type},
            {"changedFields", std::move(changes)}, {"snapshotData", data}, {"detectedAt", deps_.now()}}));
    }

    // The tracked columns and what identifies the external version they came from.
    static Json columns(const Json& tracked, const Json& external, const std::string& syncedAt) {
        auto patch = tracked;
        patch.set("descriptionHash", pmDescriptionHash(tracked.at("description")));
        patch.set("externalUpdatedAt", external.at("updatedAt"));
        patch.set("lastSyncedAt", syncedAt);
        return patch;
    }

    void pull(const std::vector<Json>& externalTasks) {
        const auto stored = deps_.store.tasks(project_.id);
        std::map<std::string_view, const Json*> byExternalId;
        for (const auto& task : stored) byExternalId.insert_or_assign(task.at("externalId").as_string(), &task);
        const auto bases = deps_.store.latestSnapshots(project_.id, false);
        const auto conflicts = deps_.store.pendingConflicts(project_.id);
        std::map<std::string_view, const PendingConflict*> pending;
        for (const auto& conflict : conflicts) pending.insert_or_assign(conflict.task, &conflict);

        for (const auto& item : externalTasks) {
            const auto external = pmTrackedTask(item);
            const auto found = byExternalId.find(item.at("externalId").as_string());
            if (found == byExternalId.end()) {
                create(item, external);
                continue;
            }
            const auto& row = *found->second;
            const auto& id = row.at("id").as_string();
            const auto snapshot = bases.find(id);
            const auto base = pmTrackedTask(snapshot == bases.end() ? row : snapshot->second);
            const auto waiting = pending.find(id);
            switch (planTask(base, external, row.at("dirtyFlag") == Json(1), waiting != pending.end())) {
            case SyncStep::Unchanged:
            case SyncStep::KeepLocal:
                ++unchanged_;
                break;
            case SyncStep::Await:
                // Whoever resolves it should see the newest external values.
                if (pmTrackedTaskDiffers(pmTrackedTask(waiting->second->externalVersion), external))
                    deps_.store.refreshConflict(waiting->second->id, external);
                ++conflicts_;
                break;
            case SyncStep::ApplyExternal:
                applyExternal(row, item, base, external);
                break;
            case SyncStep::Conflict:
                resolve(row, item, base, pmTrackedTask(row), external);
                break;
            }
        }
    }

    void create(const Json& item, const Json& external) {
        const auto id = deps_.newId();
        auto task = columns(external, item, deps_.now());
        task.set("id", id);
        task.set("projectId", project_.id);
        task.set("externalId", item.at("externalId"));
        task.set("externalUrl", item.at("externalUrl"));
        deps_.store.atomically([&] {
            deps_.store.createTask(task);
            snapshot(id, "created", external, external, {}, external);
        });
        news_.push_back(taskCreated(ref(task, external.at("title")), item.at("updatedAt").as_string()));
        ++created_;
    }

    void applyExternal(const Json& row, const Json& item, const Json& base, const Json& external) {
        const auto& id = row.at("id").as_string();
        const auto fields = pmChangedFields(base, external);
        const auto type = externalChangeType(base, external);
        deps_.store.atomically([&] {
            deps_.store.updateTask(id, columns(external, item, deps_.now()));
            snapshot(id, type, base, external, fields, external);
        });
        std::ranges::move(externalChange(ref(row, external.at("title")), base, external, type, fields,
                                         item.at("updatedAt").as_string()), std::back_inserter(news_));
        noteReview(id, base, external);
        ++(type == "closed" ? closed_ : updated_);
    }

    void noteReview(const std::string& id, const Json& base, const Json& next) {
        if (next.at("status") == Json("review") && base.at("status") != Json("review")) reviewed_.push_back(id);
    }

    void resolve(const Json& row, const Json& item, const Json& base, const Json& local, const Json& external) {
        const auto& id = row.at("id").as_string();
        const auto& version = item.at("updatedAt").as_string();
        const auto task = ref(row, external.at("title"));
        const auto plan = planConflict(base, local, external);
        const auto now = deps_.now();
        const auto conflict = [&](std::string_view resolution, const Json& resolved) {
            const bool done = !resolved.is_null();
            return Json::object({{"id", deps_.newId()}, {"taskId", id}, {"projectId", project_.id},
                {"localVersion", local}, {"externalVersion", external}, {"baseVersion", base}, {"resolution", resolution},
                {"resolvedData", resolved}, {"status", done ? "resolved" : "pending"}, {"createdAt", now},
                {"resolvedAt", done ? Json(now) : Json()}});
        };
        if (plan.stage == MergeStage::Model) {
            deps_.store.createConflict(conflict("claude_merge", {}));
            news_.push_back(conflictNews(ConflictNews::Pending, task, "重なった変更: " + joined(plan.overlapping), version));
            ++conflicts_;
            return;
        }
        const bool forced = plan.stage == MergeStage::ForceExternal;
        auto patch = columns(plan.merged, item, now);
        patch.set("dirtyFlag", !forced && pmTrackedTaskDiffers(external, plan.merged) ? 1 : 0);
        deps_.store.atomically([&] {
            deps_.store.updateTask(id, patch);
            // The base is the external version. Changes kept from Actio stay dirty and go out with the write-back.
            snapshot(id, externalChangeType(base, external), base, external, pmChangedFields(base, external), external);
            if (forced) deps_.store.createConflict(conflict("force_external", plan.merged));
        });
        news_.push_back(forced
            ? conflictNews(ConflictNews::ForcedExternal, task, plan.reason + "外部の値を採用しました", version)
            : conflictNews(ConflictNews::AutoMerged, task, "両側の変更をフィールド単位でマージしました", version));
        noteReview(id, base, plan.merged);
        ++updated_;
    }

    void pushDirty() {
        std::set<std::string, std::less<>> waiting;
        for (const auto& conflict : deps_.store.pendingConflicts(project_.id)) waiting.insert(conflict.task);
        auto dirty = deps_.store.dirtyTasks(project_.id);
        std::erase_if(dirty, [&](const Json& task) { return waiting.contains(task.at("id").as_string()); });
        if (dirty.empty()) return;
        const auto bases = deps_.store.latestSnapshots(project_.id, true);
        for (const auto& task : dirty) {
            const auto& id = task.at("id").as_string();
            const auto version = deps_.now();
            try {
                const auto sent = deps_.writeBack(project_, task);
                const auto stored = bases.find(id);
                const auto base = pmTrackedTask(stored == bases.end() ? task : stored->second);
                deps_.store.atomically([&] {
                    deps_.store.updateTask(id, Json::object({{"labels", sent.at("labels")}, {"dirtyFlag", 0},
                        {"externalUpdatedAt", version}, {"lastSyncedAt", version}}));
                    // The values just sent become the base, so the next pull does not read them as external changes.
                    snapshot(id, "writeback", base, sent, pmChangedFields(base, sent), sent);
                });
                news_.push_back(writebackNews(true, ref(task, task.at("title")), "Actio の変更を外部に反映しました", version));
            } catch (const portus::FetchCancelled&) {
                throw;
            } catch (const OutboundBusy&) {
                throw;
            } catch (const ExternalTimeout& error) {
                // The rest stays dirty and goes out with the next synchronization.
                errors_.push_back("Writeback stopped at " + id + ": " + error.what());
                return;
            } catch (const std::exception& error) {
                errors_.push_back("Writeback failed for " + id + ": " + error.what());
                news_.push_back(writebackNews(false, ref(task, task.at("title")), error.what(), version));
            }
        }
    }

    const Project& project_;
    const SyncDeps& deps_;
    std::vector<Notification> news_;
    std::vector<std::string> reviewed_;
    Json errors_ = Json::array();
    int created_ = 0, updated_ = 0, closed_ = 0, unchanged_ = 0, conflicts_ = 0;
};
}

SyncStep planTask(const Json& base, const Json& external, bool dirty, bool pending) {
    if (pending) return SyncStep::Await;
    // Compared with the last external values. Comparing with the stored row would read an unsent edit as an
    // external change and overwrite it.
    const bool changed = pmTrackedTaskDiffers(base, external);
    if (!changed) return dirty ? SyncStep::KeepLocal : SyncStep::Unchanged;
    return dirty ? SyncStep::Conflict : SyncStep::ApplyExternal;
}

ConflictPlan planConflict(const Json& base, const Json& local, const Json& external) { return ::augur::invoke_observed(::augur::ContractSpec{"C-171", "49e1823e", "areas/pm/sync.cpp:229"}, actio::contracts::pm_conflict_plan, [&]() -> ConflictPlan { /* augur-inject:contract-wrap:49e1823e */
    auto changed = pmChangedFields(base, external);
    if (static_cast<double>(changed.size()) / static_cast<double>(base.members().size()) > forceExternalRatio)
        return {MergeStage::ForceExternal, external, "外部の変更が大きいため", {}};
    const auto& mine = local.at("status").as_string();
    const auto& theirs = external.at("status").as_string();
    if ((mine == "open" && theirs == "closed") || (mine == "closed" && theirs == "open"))
        return {MergeStage::ForceExternal, external, "open/closed が食い違ったため", {}};
    const auto edited = pmChangedFields(base, local);
    std::erase_if(changed, [&](const std::string& field) { return std::ranges::find(edited, field) == edited.end(); });
    if (!changed.empty()) return {MergeStage::Model, {}, {}, std::move(changed)};
    return {MergeStage::FieldMerge, mergePmTrackedTask(base, local, external, Json::object()), {}, {}};
}, base, local, external); /* augur-inject:contract-end:49e1823e */ }

std::string_view externalChangeType(const Json& base, const Json& external) {
    const bool was = base.at("status") == Json("closed"), is = external.at("status") == Json("closed");
    return was == is ? "updated" : is ? "closed" : "reopened";
}

bool syncDue(const Project& project, std::int64_t now) {
    if (project.syncIntervalMinutes <= 0) return false;
    // Failed attempts count too, so a service that is down is not called every minute.
    const auto last = std::max(parseIso(project.lastSyncedAt.as_string()),
                               parseIso(project.lastSyncResult.at("attemptedAt").as_string()));
    return !last || static_cast<double>(now - *last) >= project.syncIntervalMinutes * 60'000;
}

Json syncProject(const Project& project, const SyncDeps& deps) { return ::augur::invoke_observed(::augur::ContractSpec{"C-170", "9fd1ed66", "areas/pm/sync.cpp:256"}, actio::contracts::pm_sync_project, [&]() -> Json { /* augur-inject:contract-wrap:9fd1ed66 */ return ProjectSync(project, deps).run(); }, project, deps); /* augur-inject:contract-end:9fd1ed66 */ }
}
