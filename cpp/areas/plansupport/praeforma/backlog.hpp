// Domain: planning-support
#pragma once
#include <optional>
#include <string>
#include <vector>
#include "../store/sql.hpp"

namespace actio::plansupport {
struct Registration {
    std::string id;
    bool created = false;
};
// Who registers. The verified local owner may be the assignee without a team_members row (as in POST /api/tasks).
struct Registrar {
    std::string actor;
    bool localOwner = false;
};

// The task a reviewed spec was registered as: {id, fingerprint, requirements, estimatedMinutes}, or null.
portus::Json registeredSpecTask(const Sql& sql, const std::string& reference);
std::string specRequirements(const portus::Json& detail, const std::string& note);
// `detail` is Pf's spec as read just now. Refuses when it is not the version the person reviewed.
Registration registerSpec(const Sql& sql, const std::string& team, const Registrar& registrar, const portus::Json& detail,
                          const portus::Json& input, std::int64_t now);

// {pfTaskId, id, status} of the revision tasks that already have an Actio task.
portus::Json registeredRevisionTasks(const Sql& sql, const std::string& team, const std::string& project,
                                     std::vector<std::string> tasks);
struct RevisionBacklog { std::string title, description, requirements; };
// source_ref is the idempotency key: a second registration returns the existing task.
Registration registerRevisionTask(const Sql& sql, const std::string& team, const std::string& project, const std::string& task,
                                  const Registrar& registrar, const RevisionBacklog& backlog, const portus::Json& input,
                                  std::int64_t now);
}
