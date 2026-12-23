#include "concordia_catalog.hpp"
#include "all_rows.hpp"

namespace actio {
portus::Json listOwnerTeams(portus::DbConnection& connection, portus::DbDeadline deadline) {
    const auto rows = readAllRows(connection, deadline,
        "SELECT id, slug, name FROM team_refs ORDER BY id", {}, shortRows);
    auto teams = portus::Json::array();
    for (const auto& row : rows) {
        teams.push_back(portus::Json::object({
            {"id", row.at(0).value()}, {"slug", row.at(1).value()},
            {"name", row.at(2).value()}, {"role", "leader"}
        }));
    }
    return portus::Json::object({{"teams", std::move(teams)}});
}

portus::Json listCcProjects(portus::DbConnection& connection, portus::DbDeadline deadline) {
    const auto rows = readAllRows(connection, deadline,
        "SELECT code, name, team_ids, to_char(synced_at, 'YYYY-MM-DD\"T\"HH24:MI:SS.MS\"Z\"') "
        "FROM project_refs WHERE removed_at IS NULL ORDER BY code", {}, shortRows);
    auto projects = portus::Json::array();
    for (const auto& row : rows) {
        projects.push_back(portus::Json::object({
            {"code", row.at(0).value()}, {"name", row.at(1).value()},
            {"teamIds", portus::Json::parse(row.at(2).value())}, {"syncedAt", row.at(3).value()}
        }));
    }
    return portus::Json::object({{"projects", std::move(projects)}});
}
}
