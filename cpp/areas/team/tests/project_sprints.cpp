// The Concordia project summary (the cases of tests/unit/project-sprint-summary.test.ts that the database cannot show).
#include "project_sprints.hpp"
#include "support.hpp"

namespace {
using namespace team_test;
using actio::team::summarizeProjectSprints;
constexpr std::int64_t now = 1'797'206'400'000;

Json task(const char* status, Json sprint, const char* project, double minutes, Json deadline) {
    return Json::object({{"id", "secret-id"}, {"title", "secret"}, {"assigneeId", "secret"}, {"status", status}, {"sprintId", std::move(sprint)},
        {"projectId", project}, {"estimatedMinutes", minutes}, {"executorType", "human"}, {"isCriticalPath", true}, {"deadline", std::move(deadline)}});
}

void checkSummary() {
    const auto sprint = [](const char* id, const char* status, const char* start) {
        return Json::object({{"id", id}, {"name", id}, {"status", status}, {"startsOn", start}, {"endsOn", start}, {"revision", 2}});
    };
    const Json at(static_cast<double>(now / 1000));
    const auto summary = summarizeProjectSprints("At", {{"team", Json(), Json::array({sprint("b", "planning", "2027-01-02"),
        sprint("a", "planning", "2027-01-02"), sprint("now", "active", "2027-01-01")}),
        Json::array({task("open", "now", "At", 10, at), task("open", "now", "Cc", 5, Json(at.as_number() - 1)),
                     task("done", "now", "At", 7, Json(1)), task("cancelled", "now", "At", 100, Json(1)), task("open", Json(), "At", 1, Json())})}}, now);
    const auto& team = summary.at("teams").items().front();
    require(team.at("activeSprint").at("tasks").dump() == R"({"total":4,"byStatus":{"open":2,"done":1,"cancelled":1},)"
        R"("project":{"total":3,"byStatus":{"open":1,"done":1,"cancelled":1}},"criticalPath":2,"byExecutor":{"human":4,"ai":0},)"
        R"("overdue":1,"estimatedMinutes":22,"doneMinutes":7})", "sprint totals differ");
    require(team.at("planningSprints").items().front().at("id") == "a" && team.at("backlogUnassigned").dump() == R"({"total":1,"project":1})"
        && summary.at("generatedAt") == "2026-12-14T00:00:00.000Z", "team summary differs");
    require(!summary.dump().contains("secret"), "a task's text or person left the summary");
}
}

int main() { return run({checkSummary}); }
