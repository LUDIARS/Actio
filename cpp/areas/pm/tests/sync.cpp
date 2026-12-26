// Domain: project-management
// The rules of one synchronization without PostgreSQL or outside services.
#include "sync.hpp"
#include "pm_tracked_task.hpp"
#include "support.hpp"
#include "text.hpp"

#include <functional>
#include <map>
#include <span>

namespace {
using namespace actio::pm;
using portus::Json;

struct MemoryStore final : SyncStore {
    std::vector<Json> rows, snapshots, conflicts;
    std::vector<std::pair<bool, Json>> results;
    int invalidated = 0;

    std::vector<Json> tasks(const std::string&) override { return rows; }
    std::vector<Json> dirtyTasks(const std::string&) override {
        std::vector<Json> dirty;
        for (const auto& row : rows) if (row.at("dirtyFlag") == Json(1)) dirty.push_back(row);
        return dirty;
    }
    std::map<std::string, Json, std::less<>> latestSnapshots(const std::string&, bool) override {
        std::map<std::string, Json, std::less<>> latest;
        for (const auto& snapshot : snapshots) latest.insert_or_assign(snapshot.at("taskId").as_string(), snapshot.at("snapshotData"));
        return latest;
    }
    std::vector<PendingConflict> pendingConflicts(const std::string&) override {
        std::vector<PendingConflict> pending;
        for (const auto& conflict : conflicts)
            if (conflict.at("status") == Json("pending"))
                pending.push_back({conflict.at("id").as_string(), conflict.at("taskId").as_string(), conflict.at("externalVersion")});
        return pending;
    }
    void createTask(const Json& task) override { rows.push_back(task); }
    void updateTask(const std::string&, const Json& patch) override {
        for (const auto& [field, value] : patch.members()) rows.front().set(field, value);
    }
    void createSnapshot(const Json& snapshot) override { snapshots.push_back(snapshot); }
    void createConflict(const Json& conflict) override { conflicts.push_back(conflict); }
    void refreshConflict(const std::string&, const Json& external) override { conflicts.front().set("externalVersion", external); }
    void saveResult(const std::string&, const std::string* synced, const Json& result) override { results.emplace_back(synced != nullptr, result); }
    void invalidateAnalytics(const std::string&) override { ++invalidated; }
};

struct Fixture {
    MemoryStore store;
    Json external = Json::parse(R"({"externalId":"12","externalUrl":"u","title":"題","description":"本文","status":"open","priority":"medium",
        "assignees":["alice"],"labels":["ui"],"dueDate":null,"milestoneExternalId":null,"milestoneName":null,"updatedAt":"v1"})");
    std::string outage, writeFailure;
    bool stopped = false, late = false;
    std::vector<Json> written;
    std::vector<Notification> news;
    std::vector<std::string> reviewed;
    int ids = 0;
    Project project{.id = "p", .name = "P", .source = "github"};

    Json run() {
        return syncProject(project, {store,
            [&](const Project&) -> std::vector<Json> {
                if (!outage.empty()) throw ExternalError(outage);
                return {external};
            },
            [&](const Project&, const Json& task) {
                if (stopped) throw portus::FetchCancelled();
                if (late) throw ExternalTimeout("時間切れ");
                if (!writeFailure.empty()) throw ExternalError(writeFailure);
                written.push_back(actio::pmTrackedTask(task));
                return written.back();
            },
            [&](std::span<const Notification> items) { news.assign(items.begin(), items.end()); },
            [&](const Project&, std::vector<std::string> tasks) { reviewed = std::move(tasks); },
            [] { return std::string("2026-10-02T00:00:00.000Z"); }, [&] { return "id-" + std::to_string(++ids); }});
    }
    void edit(const char* field, Json value) {
        store.rows.front().set(field, std::move(value));
        store.rows.front().set("dirtyFlag", 1);
    }
    std::string events() const {
        std::string text;
        for (const auto& item : news) text += item.event + ' ';
        return text;
    }
    const Json& row() const { return store.rows.front(); }
};

void checkCreateAndWriteBack() {
    Fixture f;
    require(f.run().at("created") == Json(1) && f.events() == "pm.task.created " && f.news.front().dedupeKey == "pm.task.created:id-1:v1"
        && f.store.snapshots.front().at("changeType") == Json("created") && f.store.results.front().first && f.store.invalidated == 1, "create differs");
    f.edit("title", "内で直した");
    auto result = f.run();
    require(result.at("unchanged") == Json(1) && f.written.size() == 1 && f.row().at("title") == Json("内で直した")
        && f.row().at("dirtyFlag") == Json(0), "unsent edit lost");
    // What was sent is the next base, so it does not come back as an external change.
    f.external.set("title", "内で直した");
    result = f.run();
    require(result.at("updated") == Json(0) && result.at("unchanged") == Json(1), "own write-back read as an external change");
    f.edit("title", "再び");
    f.writeFailure = "GitHub API error on update: 422 Unprocessable Entity";
    require(f.run().at("errors").items().front() == Json("Writeback failed for id-1: " + f.writeFailure)
        && f.row().at("dirtyFlag") == Json(1) && f.events() == "pm.writeback.failed ", "failed write-back not kept for a retry");
}

void checkExternalChanges() {
    Fixture f;
    f.run();
    f.external.set("status", "review");
    f.external.set("assignees", Json::array({"alice", "bob"}));
    require(f.run().at("updated") == Json(1) && f.reviewed == std::vector<std::string>{"id-1"}
        && f.events() == "pm.task.updated pm.task.assigned " && f.news.front().body == "変更: status, assignees"
        && f.news.back().body == "追加: bob", "external change differs");
    f.external.set("status", "closed");
    require(f.run().at("closed") == Json(1) && f.events() == "pm.task.closed ", "close differs");
    f.external.set("status", "open");
    require(f.run().at("updated") == Json(1) && f.events() == "pm.task.reopened ", "reopen differs");
    f.external.set("labels", Json::array({"ui"}));
    require(f.run().at("unchanged") == Json(1), "unchanged task updated");
}

void checkConflicts() {
    Fixture f;
    f.run();
    f.edit("description", "内");
    f.external.set("description", "外");
    require(f.run().at("conflicts") == Json(1) && f.events() == "pm.sync.conflict " && f.news.front().body == "重なった変更: description", "overlap not held");
    f.external.set("description", "外 2");
    require(f.run().at("conflicts") == Json(1) && f.store.conflicts.size() == 1 && f.written.empty()
        && f.store.conflicts.front().at("externalVersion").at("description") == Json("外 2") && f.row().at("description") == Json("内"),
        "pending conflict not kept");

    Fixture merge;
    merge.run();
    merge.edit("labels", Json::array({"ui", "local"}));
    merge.external.set("title", "外で直した");
    merge.run();
    require(merge.events() == "pm.sync.auto_merged pm.writeback.success " && merge.row().at("title") == Json("外で直した")
        && merge.written.front().at("labels") == Json::array({"ui", "local"}), "field merge differs");

    Fixture force;
    force.run();
    force.edit("title", "内");
    force.external.set("status", "closed");
    force.run();
    require(force.events() == "pm.sync.force_external " && force.row().at("title") == Json("題") && force.row().at("dirtyFlag") == Json(0)
        && force.store.conflicts.front().at("localVersion").at("title") == Json("内"), "forced external differs");
}

void checkPlans() {
    const auto base = Json::parse(R"({"title":"t","description":"d","status":"open","priority":"medium","assignees":["a"],"labels":["x","y"],
        "dueDate":null,"milestoneExternalId":null,"milestoneName":null})");
    auto external = base;
    external.set("labels", Json::array({"y", "x"}));
    require(planTask(base, external, false, false) == SyncStep::Unchanged && planTask(base, external, true, false) == SyncStep::KeepLocal
        && planTask(base, external, true, true) == SyncStep::Await, "label order counts as a change");
    // Six of nine fields stay below 70%, seven do not.
    for (const auto* field : {"title", "description", "dueDate", "milestoneExternalId", "milestoneName"}) external.set(field, "z");
    external.set("priority", "high");
    require(planConflict(base, base, external).stage == MergeStage::FieldMerge, "67% forced the external version");
    external.set("assignees", Json::array());
    require(planConflict(base, base, external).stage == MergeStage::ForceExternal, "78% did not force the external version");
}

void checkOutage() {
    Fixture f;
    f.outage = "GitHub API error: 401 Unauthorized";
    require(f.run().at("errors") == Json::array({f.outage}) && !f.store.results.front().first && f.store.invalidated == 0
        && f.store.results.front().second.at("attemptedAt").is_string(), "outage not recorded");
}

void checkStop() {
    // Stopped while writing back: no result is stored, so the next start synchronizes at once and sends the change.
    Fixture f;
    f.run();
    f.edit("title", "内");
    f.stopped = true;
    bool cancelled = false;
    try {
        f.run();
    } catch (const portus::FetchCancelled&) {
        cancelled = true;
    }
    require(cancelled && f.store.results.size() == 1 && f.row().at("dirtyFlag") == Json(1), "a stop was recorded as a failure");
    f.stopped = false;
    f.run();
    require(f.written.size() == 1 && f.row().at("dirtyFlag") == Json(0) && f.store.results.back().first, "change lost after a stop");
}

void checkTimeUp() {
    // The change stays unsent without a failure notice, and the next synchronization sends it.
    Fixture f;
    f.run();
    f.edit("title", "内");
    f.late = true;
    const auto result = f.run();
    require(result.at("errors") == Json::array({"Writeback stopped at id-1: 時間切れ"}) && !f.events().contains("writeback")
        && f.row().at("dirtyFlag") == Json(1) && f.store.results.back().first, "running out of time was not kept for the next run");
    f.late = false;
    f.run();
    require(f.written.size() == 1 && f.row().at("dirtyFlag") == Json(0), "change lost after running out of time");
}

void checkSchedule() {
    const auto now = parseIso("2026-10-02T10:00:00Z").value();
    Project project{.id = "p"};
    require(syncDue(project, now), "a new project is not due");
    project.lastSyncedAt = "2026-10-02T09:45:00.000Z";
    require(syncDue(project, now), "interval missed");
    project.lastSyncResult = Json::parse(R"({"attemptedAt":"2026-10-02T09:55:00Z"})");
    require(!syncDue(project, now), "failed attempt retried at once");
    project.lastSyncResult = {};
    project.syncIntervalMinutes = 0;
    require(!syncDue(project, now), "disabled project synchronized");
}
}

int main() {
    return runChecks(checkCreateAndWriteBack, checkExternalChanges, checkConflicts, checkPlans, checkOutage, checkStop, checkTimeUp, checkSchedule);
}
