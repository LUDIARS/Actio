// Domain: external-modules
#pragma once
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio {
// The two schedule tables an external client may delete from.
enum class PlanKind { Plan, MyPlan };

// Return {plans} of the user as full rows, bounded by the connection row cap.
portus::Json listPlans(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user);
// Insert an active plan with Node's defaults and return its row.
portus::Json createPlan(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user,
                        const portus::Json& input);
// Return {plans} of the user's my plans, special patterns first and then by descending priority.
portus::Json listMyPlans(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user);
// Insert an active my plan with Node's priority rule and return its row.
portus::Json createMyPlan(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user,
                          const portus::Json& input);
// Delete the plan with the personal events generated from it; a foreign or missing plan throws WriteError 404.
portus::Json deletePlan(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view user,
                        std::string_view plan, PlanKind kind);
}
