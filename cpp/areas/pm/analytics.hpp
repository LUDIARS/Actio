#pragma once
// Progress, bug convergence and the cached full report (modules/pm/analytics, application/analytics-report.ts).
#include <functional>
#include <set>
#include <string>
#include <vector>
#include "portus/db.hpp"
#include "portus/json.hpp"
#include "project.hpp"

namespace actio::pm {
struct AnalysisTask {
    std::string id, status, priority;
    std::vector<std::string> assignees, labels;
    std::int64_t createdAt = 0;
};
struct Closure {
    std::string task;
    std::int64_t closedAt = 0;
};
struct BugPoint {
    std::string date;
    int found = 0, fixed = 0;
    bool operator==(const BugPoint&) const = default;
};

// {windowDays, projectedCompletionDate, assignees}. An empty critical set counts every open task.
portus::Json forecastProgress(const std::vector<AnalysisTask>& tasks, const std::vector<Closure>& closures, std::int64_t now,
                              const std::set<std::string, std::less<>>& critical);
std::vector<BugPoint> bugSeries(const std::vector<AnalysisTask>& tasks, const std::vector<Closure>& closures);
portus::Json gompertzReport(std::string_view project, const std::vector<BugPoint>& series, std::int64_t now);

portus::Json readProgress(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view project);
portus::Json readGompertz(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view project);
// Cached for the project's sync interval. A sync, an edit and a resolved conflict drop it.
portus::Json readFullReport(portus::DbConnection& connection, portus::DbDeadline deadline, const Project& project);
}
