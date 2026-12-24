// Domain: external-modules
#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
// Every synced team with the same role, for the local owner and administrators.
portus::Json listAllTeams(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view role);
// The teams a user belongs to. A team that is no longer synced keeps its ID and loses its names.
portus::Json listMemberTeams(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user);
// Project active Concordia projects in code order.
portus::Json listCcProjects(portus::DbConnection& connection, portus::DbDeadline deadline);
}
