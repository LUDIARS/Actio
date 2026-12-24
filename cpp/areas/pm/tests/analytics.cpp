// Domain: project-management
// The expected figures come from running Node's analytics on the same input.
#include "analytics.hpp"
#include "evidence.hpp"
#include "reminders.hpp"
#include "support.hpp"
#include "text.hpp"

#include <array>
#include <optional>

namespace {
using namespace actio::pm;
using portus::Json;

std::int64_t at(std::string_view iso) { return parseIso(iso).value(); }

void checkForecast() {
    const auto now = at("2026-10-02T00:00:00Z");
    const std::vector<AnalysisTask> tasks{{"1", "open", "medium", {"Bob"}, {}}, {"2", "open", "medium", {"alice"}, {}},
        {"3", "open", "medium", {}, {}}, {"4", "review", "medium", {"alice"}, {}}, {"5", "closed", "medium", {"zoe"}, {}}};
    const std::vector<Closure> closures{{"2", now}, {"1", at("2026-09-20T00:00:00Z")}, {"1", at("2026-09-17T23:59:59Z")}};
    same(forecastProgress(tasks, closures, now, {}), Json::parse(R"json({"windowDays":14,"projectedCompletionDate":"2026-10-30","assignees":[
        {"assignee":"(unassigned)","remainingTasks":1,"velocityPerDay":0.14285714285714285,"daysToFinish":7},
        {"assignee":"alice","remainingTasks":2,"velocityPerDay":0.07142857142857142,"daysToFinish":28},
        {"assignee":"Bob","remainingTasks":1,"velocityPerDay":0.07142857142857142,"daysToFinish":14}]})json"), "forecast differs");
    require(forecastProgress(tasks, {}, now, {}).at("projectedCompletionDate").is_null(), "a date without any observed pace");
    require(forecastProgress(tasks, {{"1", now}}, now, {"1"}).at("projectedCompletionDate") == Json("2026-10-16"),
        "work off the critical path counted");
    require(forecastProgress({}, {}, now, {}).at("projectedCompletionDate") == Json("2026-10-02"), "finished project has no date");
}

void checkBugs() {
    const auto first = at("2026-09-01T00:00:00Z"), second = at("2026-09-02T00:00:00Z");
    const std::vector<AnalysisTask> tasks{{"b1", "closed", "", {}, {"bug"}, first}, {"b2", "open", "", {}, {"Bug"}, second},
        {"f1", "closed", "", {}, {"feature"}, first}, {"b3", "closed", "", {}, {"debug"}, second}};
    const auto series = bugSeries(tasks, {{"b1", at("2026-09-03T00:00:00Z")}, {"b1", at("2026-09-05T00:00:00Z")}, {"b2", at("2026-09-03T00:00:00Z")}});
    require(series == std::vector<BugPoint>{{"2026-09-01", 1, 0}, {"2026-09-02", 3, 1}, {"2026-09-05", 3, 2}}, "bug series differs");
}

void checkGompertz() {
    struct Case { std::vector<int> found; int total; Json converges; double confidence; std::vector<double> predicted; };
    for (const auto& [found, total, converges, confidence, predicted] : std::vector<Case>{
            {{1, 4, 9, 14, 17, 19, 20}, 26, "2026-11-09", 0.97, {1, 4.05, 8.94, 14, 18.05, 20.84, 22.61}},
            {{2, 5, 11}, 17, "2026-11-06", 0.94, {2, 6.54, 11}},
            {{1, 2, 4, 8, 16}, 24, "2026-11-10", 0.77, {1, 3.59, 7.71, 12.18, 16}},
            {{5, 9, 12, 13}, 14, "2026-11-04", 0.98, {5, 9.76, 12, 12.79}},
            {{3, 3, 3}, 3, {}, 0, {3, 3, 3}}, {{1, 2, 3}, 3, {}, 0, {1, 2, 3}}, {{1, 2}, 0, {}, 0, {1, 2}}}) {
        std::vector<BugPoint> series;
        for (std::size_t i = 0; i < found.size(); ++i) series.push_back({addDays("2026-11-01", static_cast<int>(i)), found[i], 0});
        const auto report = gompertzReport("p", series, 0);
        require(report.at("estimatedTotalBugs") == Json(total) && report.at("convergenceDate") == converges
            && report.at("confidenceLevel") == Json(confidence), "convergence differs");
        for (std::size_t i = 0; i < predicted.size(); ++i)
            require(report.at("dataPoints").items().at(i).at("predicted") == Json(predicted[i]), "predicted value differs");
    }
}

void checkTests() {
    const auto match = [](std::vector<std::string> affected, std::optional<std::vector<std::string>> repository) {
        const auto result = matchTests(affected, repository);
        std::string text = result.coverage;
        for (const auto& file : result.files) text += ' ' + file;
        return text;
    };
    require(match({"src/auth.ts", "README.md"}, {{"src/auth.ts", "tests/auth.test.ts", "tests/other.spec.ts"}}) == "found tests/auth.test.ts"
        && match({"tests/a.spec.ts"}, std::nullopt) == "found tests/a.spec.ts"
        && match({"src/x.ts"}, {{"src/x.ts"}}) == "missing" && match({"src/x.ts"}, std::nullopt) == "unknown"
        && match({}, std::vector<std::string>{}) == "unknown"
        && match({"a/x.ts"}, {{"b/__tests__/x.js", "__tests__/x.ts", "a.test/x.ts", "x.test."}}) == "found __tests__/x.ts b/__tests__/x.js",
        "test matching differs");
}

void checkReminders() {
    Project project{.id = "p", .name = "P"};
    project.reminderSettings = Json::parse(R"({"dailyCheckTime":"09:00"})");
    std::vector<Json> tasks;
    for (const auto& [id, due, status] : std::vector<std::array<const char*, 3>>{{"1", "2026-10-02", "open"}, {"2", "2026-10-05", "open"},
            {"3", "2026-10-06", "open"}, {"4", "2026-10-01", "open"}, {"5", "2026-10-01", "closed"}})
        tasks.push_back(Json::object({{"id", id}, {"title", "t"}, {"dueDate", due}, {"status", status}}));
    int loads = 0;
    const auto load = [&] { ++loads; return tasks; };
    require(projectReminders(project, at("2026-10-02T08:59:00Z"), load).empty() && loads == 0, "sent before the check time");
    const auto news = projectReminders(project, at("2026-10-02T09:00:00Z"), load);
    std::string keys;
    for (const auto& item : news) keys += item.dedupeKey + '\n';
    require(keys == "pm.deadline.warning:1:2026-10-02:2026-10-02\npm.deadline.warning:2:2026-10-05:2026-10-02\n"
        "pm.deadline.overdue:4:2026-10-01:2026-10-02\npm.report.ready:p:2026-10-02\n", "reminders differ");
    require(news.back().body == "完了 1/5 (20%)・納期間近 2 件・納期超過 1 件" && !news.back().taskId, "daily report differs");
}

void checkText() {
    require(parseIso("2026-12-01T09:00:00.5+09:00") == at("2026-12-01T00:00:00.500Z") && !parseIso("2026-02-30T00:00:00Z")
        && !parseIso("yesterday") && !parseIso("2026-12-01T00:00:00"), "ISO parsing differs");
    // U+1F600 is above U+FF21 in UTF-8 and below it in UTF-16.
    require(utf16Less("\xF0\x9F\x98\x80", "Ａ") && !utf16Less("Ａ", "\xF0\x9F\x98\x80") && utf16Less("a", "ab"), "UTF-16 order differs");
}
}

int main() { return runChecks(checkForecast, checkBugs, checkGompertz, checkTests, checkReminders, checkText); }
