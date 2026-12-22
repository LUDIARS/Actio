#pragma once
// Two-way synchronization of one PM project (modules/pm/application/sync-project.ts). REST, WebSocket and the
// periodic job all call syncProject; storage and outside services are passed in so the rules test without them.
#include <functional>
#include <map>
#include "external.hpp"
#include "notifications.hpp"
#include "project.hpp"
#include "sync_lock.hpp"

namespace actio::pm {
struct PendingConflict {
    std::string id;
    std::string task;
    portus::Json externalVersion;
};

class SyncStore {
public:
    virtual ~SyncStore() = default;
    virtual std::vector<portus::Json> tasks(const std::string& project) = 0;
    virtual std::vector<portus::Json> dirtyTasks(const std::string& project) = 0;
    // task ID -> the external values at the last synchronization
    virtual std::map<std::string, portus::Json, std::less<>> latestSnapshots(const std::string& project, bool onlyDirty) = 0;
    virtual std::vector<PendingConflict> pendingConflicts(const std::string& project) = 0;
    virtual void createTask(const portus::Json& task) = 0;
    virtual void updateTask(const std::string& id, const portus::Json& patch) = 0;
    virtual void createSnapshot(const portus::Json& snapshot) = 0;
    virtual void createConflict(const portus::Json& conflict) = 0;
    virtual void refreshConflict(const std::string& id, const portus::Json& externalVersion) = 0;
    // lastSyncedAt only moves after a complete pull.
    virtual void saveResult(const std::string& project, const std::string* lastSyncedAt, const portus::Json& result) = 0;
    virtual void invalidateAnalytics(const std::string& project) = 0;
    // The changes of one task land together.
    virtual void atomically(const std::function<void()>& work) { work(); }
};

struct SyncDeps {
    SyncStore& store;
    std::function<std::vector<portus::Json>(const Project&)> fetch;
    std::function<portus::Json(const Project&, const portus::Json& task)> writeBack;
    std::function<void(std::span<const Notification>)> notify;
    std::function<void(const Project&, std::vector<std::string> tasks)> reviewed;
    std::function<std::string()> now;  // ISO time
    std::function<std::string()> newId;
};

enum class SyncStep { Unchanged, KeepLocal, ApplyExternal, Conflict, Await };
SyncStep planTask(const portus::Json& base, const portus::Json& external, bool dirty, bool pending);
enum class MergeStage { ForceExternal, FieldMerge, Model };
struct ConflictPlan {
    MergeStage stage;
    portus::Json merged;
    std::string reason;                    // ForceExternal
    std::vector<std::string> overlapping;  // Model
};
ConflictPlan planConflict(const portus::Json& base, const portus::Json& local, const portus::Json& external);
std::string_view externalChangeType(const portus::Json& base, const portus::Json& external);
bool syncDue(const Project& project, std::int64_t now);

// {created, updated, closed, unchanged, conflicts, errors, attemptedAt, finishedAt}. External failures are listed in
// errors. The caller holds the project's SyncLock.
portus::Json syncProject(const Project& project, const SyncDeps& deps);
}
