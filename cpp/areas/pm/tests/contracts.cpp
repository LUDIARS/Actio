// Domain: project-management
// The predicates accept what the functions return and refuse a broken result.
#include "contracts/pm_conflict_plan_contract.hpp"
#include "contracts/pm_auto_merge_contract.hpp"
#include "contracts/pm_forecast_contract.hpp"
#include "contracts/pm_gompertz_contract.hpp"
#include "contracts/pm_match_tests_contract.hpp"
#include "contracts/pm_project_deleted_contract.hpp"
#include "contracts/pm_project_reminders_contract.hpp"
#include "contracts/pm_sync_project_contract.hpp"
#include "analytics.hpp"
#include "evidence.hpp"
#include "reminders.hpp"
#include "support.hpp"
#include "sync.hpp"

#include <optional>

namespace {
using namespace actio::pm;
namespace contracts = actio::contracts;
using portus::Json;

void checkSync() {
    const auto result = Json::parse(R"({"created":1,"updated":0,"closed":0,"unchanged":0,"conflicts":0,"errors":[],"attemptedAt":"1","finishedAt":"2"})");
    auto broken = result;
    broken.set("finishedAt", "0");
    require(contracts::pm_sync_project.post(result, 0, 0) && !contracts::pm_sync_project.post(broken, 0, 0), "C-170 differs");

    const auto base = Json::parse(R"({"title":"t","description":"d","status":"open","priority":"medium","assignees":[],"labels":[],
        "dueDate":null,"milestoneExternalId":null,"milestoneName":null})");
    auto local = base, external = base;
    local.set("title", "a");
    require(contracts::pm_conflict_plan.post(planConflict(base, local, external), base, local, external), "C-171 refuses a field merge");
    external.set("title", "b");
    auto plan = planConflict(base, local, external);
    require(contracts::pm_conflict_plan.post(plan, base, local, external), "C-171 refuses an overlap");
    plan.merged = base;
    require(!contracts::pm_conflict_plan.post(plan, base, local, external), "C-171 accepts a merged overlap");

    const auto merged = Json::object({{"conflictId", "c"}, {"resolution", "claude_merge"}, {"resolvedData", base}, {"dirty", true}});
    require(contracts::pm_auto_merge.post(merged, 0, "c") && !contracts::pm_auto_merge.post(merged, 0, "d"), "C-172 differs");
}

void checkAnalysis() {
    const std::vector<std::string> affected{"src/x.ts"};
    const std::optional<std::vector<std::string>> unknown;
    auto match = matchTests(affected, unknown);
    require(contracts::pm_match_tests.post(match, affected, unknown), "C-173 refuses unknown");
    match.coverage = "missing";
    require(!contracts::pm_match_tests.post(match, affected, unknown), "C-173 accepts missing without a file list");

    const std::vector<AnalysisTask> tasks{{"1", "open", "medium", {"a"}, {}}};
    auto forecast = forecastProgress(tasks, {}, 0, {});
    require(contracts::pm_forecast.post(forecast, tasks, 0, 0, 0), "C-174 refuses an unknown pace");
    forecast.set("projectedCompletionDate", "2026-01-01");
    require(!contracts::pm_forecast.post(forecast, tasks, 0, 0, 0), "C-174 accepts a date without a pace");

    const std::vector<BugPoint> series{{"2026-11-01", 1, 0}, {"2026-11-02", 4, 1}, {"2026-11-03", 9, 2}, {"2026-11-04", 14, 3}, {"2026-11-05", 17, 3}};
    const auto report = gompertzReport("p", series, 0);
    require(contracts::pm_gompertz.post(report, "p", series, 0) && !contracts::pm_gompertz.post(report, "q", series, 0), "C-175 differs");
}

void checkProjects() {
    Project project{.id = "p", .name = "P"};
    project.reminderSettings = Json::parse(R"({"dailyCheckTime":"00:00"})");
    auto news = projectReminders(project, 0, [] { return std::vector<Json>{}; });
    require(news.size() == 1 && contracts::pm_project_reminders.post(news, project, 0, 0), "C-176 refuses a report");
    news.front().dedupeKey = "pm.report.ready";
    require(!contracts::pm_project_reminders.post(news, project, 0, 0), "C-176 accepts a key without its project");

    struct { bool busy; bool running(std::string_view) const { return busy; } } operations{false};
    const auto deleted = Json::object({{"deleted", "p"}});
    require(contracts::pm_project_deleted.post(deleted, operations, 0, project, "u"), "C-177 refuses a deletion");
    operations.busy = true;
    require(!contracts::pm_project_deleted.post(deleted, operations, 0, project, "u"), "C-177 accepts a deletion during a sync");
}
}

int main() { return runChecks(checkSync, checkAnalysis, checkProjects); }
