// Domain: external-modules
#include "concordia_catalog.hpp"
#include "all_rows.hpp"

namespace actio {
namespace {
portus::Json teamList(const std::vector<portus::DbRow>& rows) {
    auto teams = portus::Json::array();
    for (const auto& row : rows) {
        const auto name = [&row](std::size_t column) { return row.at(column) ? portus::Json(*row.at(column)) : portus::Json(); };
        teams.push_back(portus::Json::object({{"id", row.at(0).value()}, {"slug", name(1)}, {"name", name(2)}, {"role", row.at(3).value()}}));
    }
    return portus::Json::object({{"teams", std::move(teams)}});
}
}

portus::Json listAllTeams(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view role) {
    return teamList(readAllRows(connection, deadline, "SELECT id, slug, name, $1::text FROM team_refs ORDER BY id", {role}, shortRows));
}

portus::Json listMemberTeams(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user) {
    return teamList(readAllRows(connection, deadline, R"sql(
        SELECT m.team_id, t.slug, t.name, m.role FROM team_members m LEFT JOIN team_refs t ON t.id = m.team_id
        WHERE m.user_id = $1 ORDER BY m.team_id)sql", {user}, shortRows));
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
