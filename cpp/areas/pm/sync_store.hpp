// Domain: project-management
#pragma once
#include "database.hpp"
#include "sync.hpp"

namespace actio::pm {
class PostgresSyncStore final : public SyncStore {
public:
    explicit PostgresSyncStore(Database& database) : database_(database) {}
    std::vector<portus::Json> tasks(const std::string& project) override;
    std::vector<portus::Json> dirtyTasks(const std::string& project) override;
    std::map<std::string, portus::Json, std::less<>> latestSnapshots(const std::string& project, bool onlyDirty) override;
    std::vector<PendingConflict> pendingConflicts(const std::string& project) override;
    void createTask(const portus::Json& task) override;
    void updateTask(const std::string& id, const portus::Json& patch) override;
    void createSnapshot(const portus::Json& snapshot) override;
    void createConflict(const portus::Json& conflict) override;
    void refreshConflict(const std::string& id, const portus::Json& externalVersion) override;
    void saveResult(const std::string& project, const std::string* lastSyncedAt, const portus::Json& result) override;
    void invalidateAnalytics(const std::string& project) override;
    void atomically(const std::function<void()>& work) override { database_.transaction(work); }
    void saveMilestones(const std::string& project, const std::vector<ExternalMilestone>& milestones);

private:
    Database& database_;
};
}
