// Domain: external-modules
#include "public_issue_tasks.hpp"
#include <functional>
#include <map>
#include "json_query.hpp"

namespace actio {
portus::Json publicIssueTasks(portus::DbConnection& connection, portus::DbDeadline deadline,
                              std::string_view project) {
    // The Node API selects the newest 500 visible issues before separating bounty rows.
    return queryJsonRows(connection, deadline, R"sql(
        SELECT json_build_object('id', id, 'title', title, 'summary', public_summary,
            'status', status, 'priority', priority,
            'createdAt', to_char(created_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'),
            'completedAt', to_char(completed_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'))
        FROM (
            SELECT id, title, public_summary, status, priority, created_at, completed_at, source
            FROM tasks WHERE project_id = $1 AND kind = 'issue' AND public_hidden = false
            ORDER BY created_at DESC, id DESC LIMIT 500
        ) AS latest
        WHERE source IS DISTINCT FROM 'concordia.bounty.v1'
        ORDER BY created_at DESC, id DESC
        )sql", {project});
}

void attachPublicBountyStatuses(portus::DbConnection& connection, portus::DbDeadline deadline,
                                std::string_view project, portus::Json& reports) {
    if (reports.items().empty()) return;
    auto refs = portus::Json::array();
    for (const auto& report : reports.items()) refs.push_back(report.at("reportId"));
    const auto rows = readAllRows(connection, deadline, R"sql(
        SELECT source_ref, status FROM tasks
        WHERE project_id = $1 AND public_hidden = false AND source = 'concordia.bounty.v1'
            AND source_ref IN (SELECT jsonb_array_elements_text($2::jsonb))
        )sql", {project, refs.dump()}, shortRows);
    std::map<std::string, portus::Json, std::less<>> statuses;
    for (const auto& row : rows)
        if (row.at(0) && row.at(1)) statuses.emplace(*row.at(0), *row.at(1));
    auto result = portus::Json::array();
    for (auto report : reports.items()) {
        const auto found = statuses.find(report.at("reportId").as_string());
        report.set("taskStatus", found == statuses.end() ? portus::Json() : found->second);
        result.push_back(std::move(report));
    }
    reports = std::move(result);
}
}
