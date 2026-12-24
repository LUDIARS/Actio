// Domain: project-management
#pragma once
#include <optional>
#include <string>
#include <vector>
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::pm {
// A project row for the server's own use. sourceConfig still holds the stored token, so never answer with it.
struct Project {
    std::string id;
    std::string name;
    std::string source;
    portus::Json sourceConfig;
    double syncIntervalMinutes = 15;
    portus::Json lastSyncedAt;
    portus::Json lastSyncResult;
    portus::Json reminderSettings;
    std::string ownerId;
};
std::optional<Project> findProject(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view id);
std::vector<Project> listProjects(portus::DbConnection& connection, portus::DbDeadline deadline);
void deleteProject(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view id);

// Every task of a project in PostgreSQL's order, shaped like GET /api/pm/tasks/:id. onlyDirty keeps unsent edits.
std::vector<portus::Json> listTasks(portus::DbConnection& connection, portus::DbDeadline deadline,
                                    std::string_view project, bool onlyDirty = false);
// Change only the columns the patch names. Keys are those of the task JSON.
void updateTask(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view id,
                const portus::Json& patch);
void invalidateAnalytics(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view project);
}
