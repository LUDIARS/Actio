// Domain: project-management
#include "analytics.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include "database.hpp"
#include "pm_decomposition_read.hpp"
#include "all_rows.hpp"
#include "portus/id.hpp"
#include "portus/util.hpp"
#include "text.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:271f4908 */
#include "contracts/pm_forecast_contract.hpp" /* augur-inject:contract-predicate:adfacb17 */
#include "contracts/pm_gompertz_contract.hpp" /* augur-inject:contract-predicate:394d191d */

namespace actio::pm {
namespace {
using portus::Json;
constexpr int windowDays = 14;
constexpr std::int64_t dayMs = 86'400'000;
constexpr auto unassigned = "(unassigned)";
constexpr auto reportType = "full_report";

// Math.round: halves go up.
double roundHalfUp(double value) { return std::floor(value + 0.5); }
double hundredths(double value) { return roundHalfUp(value * 100) / 100; }

struct Input {
    std::int64_t now = portus::now_ms();
    // The first six columns are what calculatePmCriticalPath and calculatePmDecomposition read.
    std::vector<portus::DbRow> rows;
    std::vector<AnalysisTask> tasks;
    std::vector<Closure> closures;
};

std::vector<std::string> texts(const std::string& json) {
    std::vector<std::string> values;
    const auto parsed = Json::parse(json);
    for (const auto& value : parsed.items()) values.push_back(value.as_string());
    return values;
}

Input load(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view project) {
    Input input;
    if (project.empty() || project.contains('\0')) return input;
    input.rows = readAllRows(connection, deadline, R"sql(
        SELECT id, title, status, estimated_hours, assignees, blocked_by, priority, labels,
            to_char(created_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"') FROM pm_tasks WHERE project_id = $1
        )sql", {project});
    for (const auto& row : input.rows)
        input.tasks.push_back({row.at(0).value(), row.at(2).value(), row.at(6).value(), texts(row.at(4).value()),
                               texts(row.at(7).value()), parseIso(row.at(8).value()).value_or(0)});
    // Closings seen on the external side and closings Actio wrote back.
    for (const auto& row : readAllRows(connection, deadline, R"sql(
            SELECT s.task_id, s.detected_at FROM pm_task_snapshots s JOIN pm_tasks t ON t.id = s.task_id
            WHERE t.project_id = $1 AND s.changed_fields->'status'->>'after' = 'closed'
            )sql", {project}))
        if (const auto at = parseIso(row.at(1).value())) input.closures.push_back({row.at(0).value(), *at});
    return input;
}

std::chrono::system_clock::time_point clockTime(std::int64_t ms) {
    return std::chrono::system_clock::time_point(std::chrono::milliseconds(ms));
}

Json progress(std::string_view project, const Input& input, const Json& criticalPath) {
    std::set<std::string, std::less<>> critical;
    for (const auto& node : criticalPath.at("path").items()) critical.insert(node.at("taskId").as_string());
    std::map<std::string, int> byStatus, byPriority;
    for (const auto& task : input.tasks) {
        ++byStatus[task.status];
        ++byPriority[task.priority];
    }
    const auto counts = [](const auto& values) {
        auto json = Json::object();
        for (const auto& [name, count] : values) json.set(name, count);
        return json;
    };
    const double total = static_cast<double>(input.tasks.size());
    const int completed = byStatus.contains("closed") ? byStatus.at("closed") : 0;
    auto forecast = forecastProgress(input.tasks, input.closures, input.now, critical);
    return Json::object({{"projectId", project}, {"totalTasks", total}, {"completedTasks", completed},
        {"completionRate", total > 0 ? hundredths(completed / total) : 0.0},
        {"projectedCompletionDate", forecast.at("projectedCompletionDate")},
        {"tasksByStatus", counts(byStatus)}, {"tasksByPriority", counts(byPriority)}, {"forecast", std::move(forecast)}});
}

struct Curve {
    double a, b, c, r2;
    double at(double t) const { return a * std::exp(-b * std::exp(-c * t)); }
};

std::optional<Curve> scored(const std::vector<BugPoint>& series, double a, double b, double c) {
    if (b <= 0 || c <= 0) return std::nullopt;
    Curve curve{a, b, c, 0};
    double sum = 0;
    for (const auto& point : series) sum += point.found;
    const double mean = sum / static_cast<double>(series.size());
    double total = 0, residual = 0;
    for (std::size_t i = 0; i < series.size(); ++i) {
        const double found = series[i].found;
        total += (found - mean) * (found - mean);
        const double error = found - curve.at(static_cast<double>(i));
        residual += error * error;
    }
    curve.r2 = std::clamp(total > 0 ? 1 - residual / total : 0.0, 0.0, 1.0);
    return curve;
}

// The three-point estimate, falling back to a fixed ceiling when it does not lie above the data.
std::optional<Curve> fit(const std::vector<BugPoint>& series) {
    const auto n = series.size(), middle = n / 2;
    const double y1 = series.front().found, y2 = series[middle].found, y3 = series.back().found;
    if (y1 <= 0 || y1 >= y2 || y2 >= y3) return std::nullopt;
    const double denominator = y1 + y3 - 2 * y2;
    if (std::abs(denominator) < 1e-10) return std::nullopt;
    const double a = (y1 * y3 - y2 * y2) / denominator;
    if (a <= 0 || a <= y3) {
        const double ceiling = y3 * 1.5;
        const double first = std::log(y1 / ceiling), last = std::log(y3 / ceiling);
        return scored(series, ceiling, -first, -std::log(last / first) / static_cast<double>(n - 1));
    }
    const double first = std::log(y1 / a), second = std::log(y2 / a);
    if (first >= 0 || second >= 0) return std::nullopt;
    return scored(series, a, -first, -std::log(second / first) / static_cast<double>(middle));
}
}

Json forecastProgress(const std::vector<AnalysisTask>& tasks, const std::vector<Closure>& closures, std::int64_t now,
                      const std::set<std::string, std::less<>>& critical) { return ::augur::invoke_observed(::augur::ContractSpec{"C-174", "ca6dd87b", "areas/pm/analytics.cpp:127"}, actio::contracts::pm_forecast, [&]() -> Json { /* augur-inject:contract-wrap:ca6dd87b */
    std::map<std::string_view, std::string> owners;
    for (const auto& task : tasks) owners.emplace(task.id, task.assignees.empty() ? unassigned : task.assignees.front());
    std::map<std::string, int> closed;
    int recent = 0;
    for (const auto& closure : closures) {
        if (closure.closedAt < now - windowDays * dayMs || closure.closedAt > now) continue;
        ++recent;
        const auto owner = owners.find(closure.task);
        ++closed[owner == owners.end() ? unassigned : owner->second];
    }
    std::map<std::string, int, decltype([](const std::string& a, const std::string& b) {
        // Names the locale treats as equal still count separately.
        return localeLess(a, b) || (!localeLess(b, a) && a < b);
    })> remaining;
    for (const auto& task : tasks)
        if (task.status != "closed" && (critical.empty() || critical.contains(task.id))) ++remaining[owners.at(task.id)];

    auto assignees = Json::array();
    double longest = 0;
    bool known = true;
    for (const auto& [owner, count] : remaining) {
        // Unassigned work is assumed to go at the pace of the whole team.
        const double velocity = static_cast<double>(owner == unassigned ? recent : closed.contains(owner) ? closed.at(owner) : 0) / windowDays;
        const auto days = velocity > 0 ? std::optional(count / velocity) : std::nullopt;
        assignees.push_back(Json::object({{"assignee", owner}, {"remainingTasks", count}, {"velocityPerDay", velocity},
                                          {"daysToFinish", days ? Json(*days) : Json()}}));
        known = known && days;
        longest = std::max(longest, days.value_or(0));
    }
    const auto date = !known ? Json() : Json(utcDay(now + static_cast<std::int64_t>(std::ceil(longest)) * dayMs));
    return Json::object({{"windowDays", windowDays}, {"projectedCompletionDate", date}, {"assignees", std::move(assignees)}});
}, tasks, closures, now, critical); /* augur-inject:contract-end:ca6dd87b */ }

std::vector<BugPoint> bugSeries(const std::vector<AnalysisTask>& tasks, const std::vector<Closure>& closures) {
    std::map<std::string_view, std::int64_t> fixedAt;
    for (const auto& closure : closures) {
        const auto [entry, first] = fixedAt.emplace(closure.task, closure.closedAt);
        if (!first) entry->second = std::max(entry->second, closure.closedAt);
    }
    std::map<std::string, std::pair<int, int>> days;
    for (const auto& task : tasks) {
        if (std::ranges::none_of(task.labels, [](const auto& label) { return portus::to_lower(label).contains("bug"); })) continue;
        ++days[utcDay(task.createdAt)].first;
        // Bugs that were already closed when they were imported have no closing of their own.
        const auto fixed = fixedAt.find(task.id);
        if (task.status == "closed") ++days[utcDay(fixed == fixedAt.end() ? task.createdAt : fixed->second)].second;
    }
    std::vector<BugPoint> series;
    int found = 0, fixed = 0;
    for (const auto& [date, counts] : days) series.push_back({date, found += counts.first, fixed += counts.second});
    return series;
}

Json gompertzReport(std::string_view project, const std::vector<BugPoint>& series, std::int64_t now) { return ::augur::invoke_observed(::augur::ContractSpec{"C-175", "10f5a3fe", "areas/pm/analytics.cpp:182"}, actio::contracts::pm_gompertz, [&]() -> Json { /* augur-inject:contract-wrap:10f5a3fe */
    const auto curve = series.size() < 3 ? std::nullopt : fit(series);
    const int found = series.empty() ? 0 : series.back().found;
    auto points = Json::array();
    for (std::size_t i = 0; i < series.size(); ++i)
        points.push_back(Json::object({{"date", series[i].date}, {"cumulativeFound", series[i].found},
            {"cumulativeFixed", series[i].fixed},
            {"predicted", curve ? hundredths(curve->at(static_cast<double>(i))) : series[i].found}}));
    Json convergence;
    if (curve) {
        const double days = std::ceil(-std::log(-std::log(0.95 * curve->a / curve->a) / curve->b) / curve->c);
        if (days > 0 && days < 365 * 5) convergence = addDays(series.front().date, static_cast<int>(days));
    }
    return Json::object({{"projectId", project}, {"generatedAt", portus::iso_time(now)}, {"totalBugsFound", found},
        {"totalBugsFixed", series.empty() ? 0 : series.back().fixed},
        {"estimatedTotalBugs", curve ? std::ceil(curve->a) : series.size() < 3 ? 0.0 : found},
        {"convergenceDate", convergence}, {"confidenceLevel", curve ? hundredths(curve->r2) : 0.0},
        {"dataPoints", std::move(points)}});
}, project, series, now); /* augur-inject:contract-end:10f5a3fe */ }

Json readProgress(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view project) {
    const auto input = load(connection, deadline, project);
    return progress(project, input, calculatePmCriticalPath(input.rows, clockTime(input.now)));
}

Json readGompertz(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view project) {
    const auto input = load(connection, deadline, project);
    const auto series = bugSeries(input.tasks, input.closures);
    auto report = gompertzReport(project, series, input.now);
    if (series.size() < 3) report.set("message", "バグデータが不十分です (最低3日分必要)");
    return report;
}

Json readFullReport(portus::DbConnection& connection, portus::DbDeadline deadline, const Project& project) {
    const auto cached = connection.query({R"sql(
        SELECT data FROM pm_analytics_cache WHERE project_id = $1 AND report_type = $2 AND expires_at >= $3
        ORDER BY generated_at DESC LIMIT 1
        )sql", {project.id, reportType, portus::iso_time(portus::now_ms())}, 1}, deadline);
    if (!cached.empty()) return Json::parse(cached.front().at(0).value());
    const auto input = load(connection, deadline, project.id);
    const auto at = clockTime(input.now);
    const auto criticalPath = calculatePmCriticalPath(input.rows, at);
    const auto generated = portus::iso_time(input.now);
    auto report = Json::object({{"projectId", project.id}, {"generatedAt", generated},
        {"progress", progress(project.id, input, criticalPath)}, {"criticalPath", criticalPath},
        {"decomposition", calculatePmDecomposition(input.rows, at).at("recommendations")},
        {"gompertz", gompertzReport(project.id, bugSeries(input.tasks, input.closures), input.now)}});
    const auto id = portus::uuidv4(), data = report.dump(),
        expires = portus::iso_time(input.now + static_cast<std::int64_t>(std::max(1.0, project.syncIntervalMinutes) * 60'000));
    connection.query({R"sql(
        INSERT INTO pm_analytics_cache (id, project_id, report_type, data, generated_at, expires_at)
        VALUES ($1, $2, $3, $4::jsonb, $5, $6)
        )sql", {id, project.id, reportType, data, generated, expires}, 0}, deadline);
    return report;
}
}
