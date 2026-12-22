#include "actio/concordia_routes.hpp"
#include <atomic>
#include <chrono>
#include <optional>
#include <string_view>
#include "actio/local_access.hpp"
#include "actio/local_owner.hpp"
#include "backlog_group_create.hpp"
#include "backlog_plan.hpp"
#include "concordia_catalog.hpp"
#include "group_events.hpp"
#include "group_schedule.hpp"
#include "issue_comments.hpp"
#include "issue_field_values.hpp"
#include "issue_links.hpp"
#include "pm_conflict_write.hpp"
#include "pm_critical_path.hpp"
#include "pm_decomposition_read.hpp"
#include "pm_project_read.hpp"
#include "planning_read.hpp"
#include "pm_project_write.hpp"
#include "pm_reminders.hpp"
#include "pm_resource_read.hpp"
#include "pm_task_validation_write.hpp"
#include "sprint_write.hpp"
#include "task_categories.hpp"
#include "task_critical_path.hpp"
#include "task_delete.hpp"
#include "task_read.hpp"
#include "task_write.hpp"
#include "team_admin.hpp"
#include "team_settings.hpp"
#include "write_body.hpp"
#include "write_input.hpp"

namespace actio {
namespace {
using Read = portus::Json (*)(portus::DbConnection&, portus::DbDeadline);
using Clock = std::chrono::steady_clock;
constexpr auto request_timeout = std::chrono::seconds(8);

portus::Reply privateJson(const portus::Json& body, int status = 200) {
    return portus::json(body, status, {{"Cache-Control", "no-store"}});
}

portus::Reply error(std::string_view message, int status) {
    return privateJson(portus::Json::object({{"error", message}}), status);
}

struct LocalRoutes {
    bool enabled;
    std::shared_ptr<portus::DbPool> pool;
    std::atomic<bool> ownerProvisioned{false};

    portus::Reply authorize(const portus::RequestContext& request,
                            std::string_view unauthenticated) const {
        if (!enabled) return error(unauthenticated, 401);
        if (!isLocalOwnerRequest(request)) return error("local_access_required", 403);
        return portus::Reply::no_content();
    }

    template<class Operation>
    portus::Reply run(Operation operation, std::string_view unavailable = "Database unavailable") {
        if (!pool) return error(unavailable, 503);
        try {
            const bool needsAnchor = !ownerProvisioned.load();
            const auto deadline = Clock::now() + request_timeout;
            auto connection = pool->acquire(deadline);
            if (needsAnchor) {
                provisionLocalOwner(*connection, deadline);
                ownerProvisioned.store(true);
            }
            return operation(*connection, deadline);
        } catch (const portus::DbTimeout&) {
            return error(unavailable, 503);
        } catch (const portus::DbDisconnected&) {
            return error(unavailable, 503);
        }
    }

    portus::Reply read(portus::RequestContext& request, Read operation,
                       std::string_view unauthenticated) {
        const auto access = authorize(request, unauthenticated);
        if (access.status != 204) return access;
        const auto profile = [&request] {
            auto owner = localOwnerProfile();
            if (request.state.at(localAccessKey) == portus::Json(throughAccess)) owner.set("access", throughAccess);
            return privateJson(owner);
        };
        // Profile reads stop needing a DB lease once the idempotent insert succeeds.
        if (!operation && ownerProvisioned.load()) return profile();
        return run([&](portus::DbConnection& connection, portus::DbDeadline deadline) {
            return operation ? privateJson(operation(connection, deadline)) : profile();
        });
    }

    template<class Operation>
    portus::Reply localJson(const portus::RequestContext& request, Operation operation) {
        const auto access = authorize(request, "Authentication required");
        if (access.status != 204) return access;
        try {
            return run([&](portus::DbConnection& connection, portus::DbDeadline deadline) {
                return privateJson(operation(connection, deadline));
            });
        } catch (const WriteError& invalid) {
            return error(invalid.what(), invalid.status);
        }
    }

    portus::Reply list(const portus::RequestContext& request) {
        const auto access = authorize(request, "Authentication required");
        if (access.status != 204) return access;
        TaskListQuery input;
        try {
            input = parseTaskListQuery(request.query);
        } catch (const std::invalid_argument& invalid) {
            return error(invalid.what(), 400);
        }
        return run([&input](portus::DbConnection& connection, portus::DbDeadline deadline) {
            if (!input.team.empty() && !taskTeamExists(connection, deadline, input.team))
                return error("Forbidden", 403);
            return privateJson(input.currentSprint ? readCurrentSprintTasks(connection, deadline, input)
                                                   : readTaskPage(connection, deadline, input));
        }, "Task list temporarily unavailable");
    }

    portus::Reply detail(const portus::RequestContext& request) {
        const auto access = authorize(request, "Authentication required");
        if (access.status != 204) return access;
        const auto& id = request.params.at("id").as_string();
        if (id.empty() || id.contains('\0')) return error("Task not found", 404);
        return run([&id](portus::DbConnection& connection, portus::DbDeadline deadline) {
            auto task = readTaskDetail(connection, deadline, id);
            if (task.is_null()) return error("Task not found", 404);
            return privateJson(portus::Json::object({{"task", std::move(task)}}));
        });
    }

    portus::Reply criticalPath(const portus::RequestContext& request) {
        const auto& team = request.params.at("teamId").as_string();
        if (team.empty() || team.contains('\0')) return error("teamId is required", 400);
        if (!enabled) return error("Forbidden", 403);
        const auto access = authorize(request, "Forbidden");
        if (access.status != 204) return access;
        return run([&team](portus::DbConnection& connection, portus::DbDeadline deadline) {
            if (!taskTeamExists(connection, deadline, team)) return error("Forbidden", 403);
            return privateJson(readTeamCriticalPath(connection, deadline, team));
        });
    }

    using PmRead = portus::Json (*)(portus::DbConnection&, portus::DbDeadline, std::string_view);

    portus::Reply pmRead(const portus::RequestContext& request, PmRead operation,
                         std::string_view missing = "Project not found") {
        const auto access = authorize(request, "Authentication required");
        if (access.status != 204) return access;
        const auto& id = request.params.at("id").as_string();
        return run([&](portus::DbConnection& connection, portus::DbDeadline deadline) {
            const auto result = operation(connection, deadline, id);
            return result.is_null() ? error(missing, 404) : privateJson(result);
        });
    }

    portus::Reply removeTask(const portus::RequestContext& request) {
        const auto access = authorize(request, "Authentication required");
        if (access.status != 204) return access;
        try {
            const auto& id = request.params.at("id").as_string();
            return run([&id](portus::DbConnection& connection, portus::DbDeadline deadline) {
                return privateJson(deleteTask(connection, deadline, id));
            });
        } catch (const WriteError& invalid) {
            return error(invalid.what(), invalid.status);
        }
    }

    portus::Reply removeCategory(const portus::RequestContext& request) {
        const auto access = authorize(request, "Authentication required");
        if (access.status != 204) return access;
        try {
            const auto& name = request.params.at("name").as_string();
            return run([&name](portus::DbConnection& connection, portus::DbDeadline deadline) {
                return privateJson(unregisterTaskCategory(connection, deadline, name));
            });
        } catch (const WriteError& invalid) {
            return error(invalid.what(), invalid.status);
        }
    }

    using TeamRead = portus::Json (*)(portus::DbConnection&, portus::DbDeadline, std::string_view);

    // Team role routes answer 403 for every caller that does not hold the team, as Node does.
    portus::Reply teamRead(const portus::RequestContext& request, TeamRead operation) {
        if (!enabled) return error("Forbidden", 403);
        const auto access = authorize(request, "Forbidden");
        if (access.status != 204) return access;
        const auto& team = request.params.at("teamId").as_string();
        return run([&](portus::DbConnection& connection, portus::DbDeadline deadline) {
            const auto result = operation(connection, deadline, team);
            return result.is_null() ? error("Forbidden", 403) : privateJson(result);
        });
    }

    // The local owner may administer memberships without holding any team, as Node allows.
    portus::Reply memberships(const portus::RequestContext& request) {
        if (!enabled) return error("Forbidden", 403);
        const auto access = authorize(request, "Forbidden");
        if (access.status != 204) return access;
        const auto& user = request.params.at("userId").as_string();
        return run([&user](portus::DbConnection& connection, portus::DbDeadline deadline) {
            return privateJson(listUserMemberships(connection, deadline, user));
        });
    }

    portus::Reply patchSettings(const portus::RequestContext& request) {
        if (!enabled) return error("Forbidden", 403);
        const auto access = authorize(request, "Forbidden");
        if (access.status != 204) return access;
        const auto& team = request.params.at("teamId").as_string();
        std::optional<std::pair<std::string, int>> invalidBody;
        portus::Json patch;
        try {
            patch = parseWriteBody(request.body);
        } catch (const WriteError& invalid) {
            invalidBody.emplace(invalid.status == 400 ? "Invalid JSON body" : invalid.what(), invalid.status);
        }
        return run([&](portus::DbConnection& connection, portus::DbDeadline deadline) {
            // Node checks the team role before it reads the body.
            if (team.contains('\0') || !taskTeamExists(connection, deadline, team)) return error("Forbidden", 403);
            if (invalidBody) return error(invalidBody->first, invalidBody->second);
            try {
                validateTeamSettingsPatch(patch);
                return privateJson(patchTeamSettings(connection, deadline, team, patch));
            } catch (const TeamSettingsError& invalid) {
                return privateJson(portus::Json::object({{"error", invalid.what()}, {"issues", invalid.issues}}), 400);
            } catch (const WriteError& invalid) {
                return error(invalid.what(), invalid.status);
            }
        });
    }

    portus::Reply putMember(const portus::RequestContext& request) {
        if (!enabled) return error("Forbidden", 403);
        const auto access = authorize(request, "Forbidden");
        if (access.status != 204) return access;
        // Node looks at the ID before it reads the body.
        if (request.params.at("userId").as_string().starts_with("ai:"))
            return error("AI members are managed through /api/teams/:teamId/ai-members", 400);
        try {
            portus::Json input;
            try {
                input = parseWriteBody(request.body);
            } catch (const WriteError& invalid) {
                // Node reads an unparsable or non-object body as a missing role.
                if (invalid.status != 400) throw;
                throw WriteError("role is required");
            }
            teamMemberRole(input);
            const auto& team = request.params.at("teamId").as_string();
            const auto& user = request.params.at("userId").as_string();
            return run([&](portus::DbConnection& connection, portus::DbDeadline deadline) {
                return privateJson(putTeamMember(connection, deadline, team, user, input));
            });
        } catch (const WriteError& invalid) {
            return error(invalid.what(), invalid.status);
        }
    }

    portus::Reply deleteMember(const portus::RequestContext& request) {
        if (!enabled) return error("Forbidden", 403);
        const auto access = authorize(request, "Forbidden");
        if (access.status != 204) return access;
        const auto& team = request.params.at("teamId").as_string();
        const auto& user = request.params.at("userId").as_string();
        try {
            return run([&](portus::DbConnection& connection, portus::DbDeadline deadline) {
                return privateJson(removeTeamMember(connection, deadline, team, user));
            });
        } catch (const WriteError& invalid) {
            return error(invalid.what(), invalid.status);
        }
    }

    // Planning routes check the team role (403) before the sprint, group or body, as Node does.
    template<class Operation>
    portus::Reply planning(const portus::RequestContext& request, Operation operation) {
        if (!enabled) return error("Forbidden", 403);
        const auto access = authorize(request, "Forbidden");
        if (access.status != 204) return access;
        const auto& team = request.params.at("teamId").as_string();
        try {
            return run([&](portus::DbConnection& connection, portus::DbDeadline deadline) {
                if (team.empty() || team.contains('\0') || !taskTeamExists(connection, deadline, team))
                    return error("Forbidden", 403);
                return operation(connection, deadline, team);
            });
        } catch (const WriteError& invalid) {
            return error(invalid.what(), invalid.status);
        }
    }

    portus::Reply reorder(const portus::RequestContext& request) {
        std::optional<WriteError> invalidBody;
        portus::Json input;
        try {
            input = parseWriteBody(request.body);
        } catch (const WriteError& invalid) {
            invalidBody.emplace(invalid);
        }
        return planning(request, [&](portus::DbConnection& connection, portus::DbDeadline deadline,
                                     std::string_view team) {
            if (invalidBody) throw *invalidBody;
            return privateJson(reorderBacklog(connection, deadline, team, input));
        });
    }

    // Group routes check membership (403) before the event or the body, as Node does.
    template<class Operation>
    portus::Reply group(const portus::RequestContext& request, bool readsBody, Operation operation) {
        const auto access = authorize(request, "Authentication required");
        if (access.status != 204) return access;
        std::optional<WriteError> invalidBody;
        portus::Json input;
        if (readsBody) {
            try {
                input = parseWriteBody(request.body);
            } catch (const WriteError& invalid) {
                invalidBody.emplace(invalid);
            }
        }
        const auto& id = request.params.at("id").as_string();
        try {
            return run([&](portus::DbConnection& connection, portus::DbDeadline deadline) {
                requireGroupMember(connection, deadline, id);
                const auto body = [&]() -> const portus::Json& {
                    if (invalidBody) throw *invalidBody;
                    return input;
                };
                return operation(connection, deadline, id, body);
            });
        } catch (const WriteError& invalid) {
            return error(invalid.what(), invalid.status);
        }
    }

    template<class Operation>
    portus::Reply write(const portus::RequestContext& request, std::string_view unauthenticated,
                        Operation operation, const char* unreadable = nullptr) {
        const auto access = authorize(request, unauthenticated);
        if (access.status != 204) return access;
        try {
            portus::Json input;
            try {
                input = parseWriteBody(request.body);
            } catch (const WriteError& invalid) {
                // Most routes answer in the words of Node's error handler; a few have their own.
                if (!unreadable || invalid.status != 400) throw;
                throw WriteError(unreadable);
            }
            return run([&](portus::DbConnection& connection, portus::DbDeadline deadline) {
                return operation(connection, deadline, input);
            });
        } catch (const WriteError& invalid) {
            return error(invalid.what(), invalid.status);
        }
    }
};

// Team membership, settings and project routes used by the front end's team administration.
void addTeamAdminRoutes(portus::HttpServerOptions& options, const std::shared_ptr<LocalRoutes>& routes) {
    using Request = portus::RequestContext;
    options.routes.emplace_back("GET", "/api/teams/memberships/{userId}",
        [routes](Request& request) { return routes->memberships(request); });
    options.routes.emplace_back("GET", "/api/teams/{teamId}/members",
        [routes](Request& request) { return routes->teamRead(request, listTeamMembers); });
    options.routes.emplace_back("PUT", "/api/teams/{teamId}/members/{userId}",
        [routes](Request& request) { return routes->putMember(request); });
    options.routes.emplace_back("DELETE", "/api/teams/{teamId}/members/{userId}",
        [routes](Request& request) { return routes->deleteMember(request); });
    options.routes.emplace_back("GET", "/api/teams/{teamId}/settings",
        [routes](Request& request) { return routes->teamRead(request, readTeamSettings); });
    options.routes.emplace_back("PATCH", "/api/teams/{teamId}/settings",
        [routes](Request& request) { return routes->patchSettings(request); });
    options.routes.emplace_back("GET", "/api/teams/{teamId}/projects",
        [routes](Request& request) { return routes->teamRead(request, listTeamProjects); });
}

// Planning screen reads and backlog mutations.
void addBacklogPlanRoutes(portus::HttpServerOptions& options, const std::shared_ptr<LocalRoutes>& routes) {
    using Request = portus::RequestContext;
    using portus::DbConnection;
    using portus::DbDeadline;
    options.routes.emplace_back("GET", "/api/teams/{teamId}/planning", [routes](Request& request) {
        return routes->planning(request, [](DbConnection& connection, DbDeadline deadline, std::string_view team) {
            return portus::Reply(200, readPlanning(connection, deadline, team),
                {{"Content-Type", "application/json; charset=utf-8"}, {"Cache-Control", "no-store"}});
        });
    });
    options.routes.emplace_back("POST", "/api/teams/{teamId}/planning/groups", [routes](Request& request) {
        return routes->planning(request, [&](DbConnection& connection, DbDeadline deadline, std::string_view team) {
            const auto id = createBacklogGroup(connection, deadline, team, parseWriteBody(request.body));
            return privateJson(portus::Json::object({{"id", id}}), 201);
        });
    });
    options.routes.emplace_back("GET", "/api/teams/{teamId}/planning/sprints/{id}/history", [routes](Request& request) {
        return routes->planning(request, [&](DbConnection& connection, DbDeadline deadline, std::string_view team) {
            return privateJson(readSprintHistory(connection, deadline, team, request.params.at("id").as_string()));
        });
    });
    options.routes.emplace_back("DELETE", "/api/teams/{teamId}/planning/groups/{id}", [routes](Request& request) {
        return routes->planning(request, [&](DbConnection& connection, DbDeadline deadline, std::string_view team) {
            return privateJson(ungroupBacklog(connection, deadline, team, request.params.at("id").as_string()));
        });
    });
    options.routes.emplace_back("PUT", "/api/teams/{teamId}/planning/order",
        [routes](Request& request) { return routes->reorder(request); });
}
// Group events and timetable schedules used by the group screen.
void addGroupEventRoutes(portus::HttpServerOptions& options, const std::shared_ptr<LocalRoutes>& routes) {
    using Request = portus::RequestContext;
    using portus::DbConnection;
    using portus::DbDeadline;
    options.routes.emplace_back("GET", "/api/groups/{id}/events", [routes](Request& request) {
        return routes->group(request, false, [](DbConnection& connection, DbDeadline deadline, std::string_view id,
                                                const auto&) {
            return privateJson(listGroupEvents(connection, deadline, id));
        });
    });
    options.routes.emplace_back("POST", "/api/groups/{id}/events", [routes](Request& request) {
        return routes->group(request, true, [](DbConnection& connection, DbDeadline deadline, std::string_view id,
                                               const auto& body) {
            return privateJson(portus::Json::object({{"event", createGroupEvent(connection, deadline, id, body())}}), 201);
        });
    });
    options.routes.emplace_back("PUT", "/api/groups/{id}/events/{eventId}", [routes](Request& request) {
        return routes->group(request, true, [&](DbConnection& connection, DbDeadline deadline, std::string_view id,
                                                const auto& body) {
            const auto& event = request.params.at("eventId").as_string();
            requireGroupEvent(connection, deadline, id, event);
            return privateJson(portus::Json::object({{"event", updateGroupEvent(connection, deadline, id, event, body())}}));
        });
    });
    options.routes.emplace_back("DELETE", "/api/groups/{id}/events/{eventId}", [routes](Request& request) {
        return routes->group(request, false, [&](DbConnection& connection, DbDeadline deadline, std::string_view id,
                                                 const auto&) {
            return privateJson(deleteGroupEvent(connection, deadline, id, request.params.at("eventId").as_string()));
        });
    });
    options.routes.emplace_back("POST", "/api/groups/{id}/schedules", [routes](Request& request) {
        return routes->group(request, true, [](DbConnection& connection, DbDeadline deadline, std::string_view id,
                                               const auto& body) {
            return privateJson(portus::Json::object({{"schedule", createGroupSchedule(connection, deadline, id, body())}}), 201);
        });
    });
}

// Sprint creation and changes used by the planning screen.
IssueTarget extensionTarget(const portus::RequestContext& request) {
    return parseIssueTarget(request.params.at("type").as_string(), request.params.at("id").as_string());
}

void addIssueExtensionRoutes(portus::HttpServerOptions& options, const std::shared_ptr<LocalRoutes>& routes,
                             const std::shared_ptr<IssueFields>& fields,
                             const std::shared_ptr<CommentEvents>& events) {
    using portus::RequestContext;
    const auto list = [&options, &routes](std::string_view path, auto operation) {
        options.routes.emplace_back("GET", std::string(path), [routes, operation](RequestContext& request) {
            return routes->localJson(request, [&](auto& connection, auto deadline) {
                return operation(connection, deadline, extensionTarget(request));
            });
        });
    };
    list("/api/links/{type}/{id}", readIssueLinks);
    list("/api/comments/{type}/{id}", readIssueComments);
    list("/api/custom-fields/{type}/{id}", readIssueFieldValues);
    options.routes.emplace_back("POST", "/api/links", [routes](RequestContext& request) {
        return routes->write(request, "Authentication required", [](auto& connection, auto deadline, const auto& input) {
            return privateJson(createIssueLink(connection, deadline, input));
        });
    });
    options.routes.emplace_back("DELETE", "/api/links/{id}", [routes](RequestContext& request) {
        return routes->localJson(request, [&](auto& connection, auto deadline) {
            return deleteIssueLink(connection, deadline, request.params.at("id").as_string());
        });
    });
    options.routes.emplace_back("POST", "/api/comments", [routes, events](RequestContext& request) {
        portus::Json event;
        auto result = routes->write(request, "Authentication required", [&](auto& connection, auto deadline, const auto& input) {
            auto created = createIssueComment(connection, deadline, input);
            event = issueCommentCreated(created.at("id").as_string(), input);
            return privateJson(created);
        });
        if (result.status == 200) events->created(event, request.log);
        return result;
    });
    options.routes.emplace_back("PATCH", "/api/comments/{id}", [routes](RequestContext& request) {
        return routes->write(request, "Authentication required", [&](auto& connection, auto deadline, const auto& input) {
            return privateJson(updateIssueComment(connection, deadline, request.params.at("id").as_string(), input));
        });
    });
    options.routes.emplace_back("DELETE", "/api/comments/{id}", [routes](RequestContext& request) {
        return routes->localJson(request, [&](auto& connection, auto deadline) {
            return deleteIssueComment(connection, deadline, request.params.at("id").as_string());
        });
    });
    options.routes.emplace_back("DELETE", "/api/custom-fields/{moduleId}/{fieldId}/{type}/{id}",
        [routes](RequestContext& request) {
            return routes->localJson(request, [&](auto& connection, auto deadline) {
                return deleteIssueFieldValue(connection, deadline, extensionTarget(request),
                    request.params.at("moduleId").as_string(), request.params.at("fieldId").as_string());
            });
        });
    options.routes.emplace_back("GET", "/api/custom-fields/definitions", [routes, fields](RequestContext& request) {
        const auto access = routes->authorize(request, "Authentication required");
        if (access.status != 204) return access;
        return privateJson(portus::Json::object({{"fields", fields->list()}}));
    });
    options.routes.emplace_back("PUT", "/api/custom-fields/{moduleId}/{fieldId}/{type}/{id}",
        [routes, fields](RequestContext& request) {
            return routes->write(request, "Authentication required", [&](auto& connection, auto deadline, const auto& input) {
                const auto& module = request.params.at("moduleId").as_string();
                const auto& field = request.params.at("fieldId").as_string();
                return privateJson(putIssueFieldValue(connection, deadline, extensionTarget(request),
                    module, field, fields->find(module, field), input));
            });
        });
}

void addSprintWriteRoutes(portus::HttpServerOptions& options, const std::shared_ptr<LocalRoutes>& reader) {
    options.routes.emplace_back("POST", "/api/teams/{teamId}/planning/sprints", [reader](portus::RequestContext& request) {
        return reader->write(request, "Forbidden", [&](auto& connection, auto deadline, const auto& input) {
            const auto& team = request.params.at("teamId").as_string();
            if (team.empty() || team.contains('\0')) throw WriteError("teamId is required");
            return privateJson(portus::Json::object({{"sprint", createSprint(connection, deadline, team, input)}}), 201);
        });
    });
    options.routes.emplace_back("PATCH", "/api/teams/{teamId}/planning/sprints/{id}", [reader](portus::RequestContext& request) {
        return reader->write(request, "Forbidden", [&](auto& connection, auto deadline, const auto& input) {
            const auto& team = request.params.at("teamId").as_string();
            const auto& id = request.params.at("id").as_string();
            if (team.empty() || team.contains('\0')) throw WriteError("teamId is required");
            if (id.empty() || id.contains('\0')) throw WriteError("スプリントが見つかりません", 404);
            return privateJson(portus::Json::object({{"sprint", changeSprint(connection, deadline, team, id, input)}}));
        });
    });
}

void addPmRoutes(portus::HttpServerOptions& options, const std::shared_ptr<LocalRoutes>& reader) {
    options.routes.emplace_back("GET", "/api/pm/projects", [reader](portus::RequestContext& request) {
        return reader->read(request, listPmProjects, "Authentication required");
    });
    options.routes.emplace_back("POST", "/api/pm/projects", [reader](portus::RequestContext& request) {
        return reader->write(request, "Authentication required", [](auto& connection, auto deadline, const auto& input) {
            return privateJson(createPmProject(connection, deadline, input), 201);
        });
    });
    const auto read = [&](const char* method, const char* path, LocalRoutes::PmRead operation,
                          std::string_view missing = "Project not found") {
        options.routes.emplace_back(method, path, [reader, operation, missing](portus::RequestContext& request) {
            return reader->pmRead(request, operation, missing);
        });
    };
    const auto update = [&](const char* path, auto operation) {
        options.routes.emplace_back("PUT", path, [reader, operation](portus::RequestContext& request) {
            return reader->write(request, "Authentication required", [&](auto& connection, auto deadline, const auto& input) {
                return privateJson(operation(connection, deadline, request.params.at("id").as_string(), input));
            });
        });
    };
    read("GET", "/api/pm/projects/{id}", readPmProject);
    update("/api/pm/projects/{id}", updatePmProject);
    read("GET", "/api/pm/projects/{id}/tasks", listPmTasks);
    read("GET", "/api/pm/projects/{id}/conflicts", listPmConflicts);
    options.routes.emplace_back("POST", "/api/pm/conflicts/{id}/resolve", [reader](portus::RequestContext& request) {
        return reader->write(request, "Authentication required", [&](auto& connection, auto deadline, const auto& input) {
            return privateJson(resolvePmConflict(connection, deadline, request.params.at("id").as_string(), input));
        });
    });
    read("GET", "/api/pm/projects/{id}/reminders", readPmReminders);
    update("/api/pm/projects/{id}/reminders", updatePmReminders);
    read("POST", "/api/pm/projects/{id}/reminders/test", previewPmReminders);
    read("GET", "/api/pm/projects/{id}/analytics/critical-path", readPmCriticalPath);
    read("GET", "/api/pm/projects/{id}/analytics/decomposition", readPmDecomposition);
    read("GET", "/api/pm/tasks/{id}", readPmTask, "Task not found");
    read("GET", "/api/pm/tasks/{id}/history", readPmTaskHistory);
    read("GET", "/api/pm/tasks/{id}/validation", readPmTaskValidation, "No validation found");
    read("POST", "/api/pm/tasks/{id}/validate", validatePmTask, "Task not found");
}
}

void addConcordiaReadRoutes(portus::HttpServerOptions& options, bool localMode,
                            std::shared_ptr<portus::DbPool> pool, std::shared_ptr<IssueFields> fields,
                            std::shared_ptr<CommentEvents> events) {
    auto reader = std::make_shared<LocalRoutes>(localMode, std::move(pool));
    options.routes.emplace_back("GET", "/api/auth/me", [reader](portus::RequestContext& request) {
        return reader->read(request, nullptr, "No token provided");
    });
    options.routes.emplace_back("GET", "/api/teams", [reader](portus::RequestContext& request) {
        return reader->read(request, listOwnerTeams, "Authentication required");
    });
    addTeamAdminRoutes(options, reader);
    addBacklogPlanRoutes(options, reader);
    addGroupEventRoutes(options, reader);
    addIssueExtensionRoutes(options, reader, fields, events);
    options.routes.emplace_back("GET", "/api/projects/cc",[reader](portus::RequestContext& request) {
        return reader->read(request, listCcProjects, "Authentication required");
    });
    addPmRoutes(options, reader);
    options.routes.emplace_back("GET", "/api/teams/{teamId}/critical-path", [reader](portus::RequestContext& request) {
        return reader->criticalPath(request);
    });
    options.routes.emplace_back("GET", "/api/tasks", [reader](portus::RequestContext& request) {
        return reader->list(request);
    });
    options.routes.emplace_back("GET", "/api/tasks/categories", [reader](portus::RequestContext& request) {
        return reader->read(request, readTaskCategories, "Authentication required");
    });
    options.routes.emplace_back("POST", "/api/tasks/categories", [reader](portus::RequestContext& request) {
        return reader->write(request, "Authentication required", [](auto& connection, auto deadline, const auto& input) {
            return privateJson(registerTaskCategory(connection, deadline, input), 201);
        });
    });
    options.routes.emplace_back("DELETE", "/api/tasks/categories/{name}", [reader](portus::RequestContext& request) {
        return reader->removeCategory(request);
    });
    options.routes.emplace_back("GET", "/api/tasks/{id}", [reader](portus::RequestContext& request) {
        return reader->detail(request);
    });
    options.routes.emplace_back("DELETE", "/api/tasks/{id}", [reader](portus::RequestContext& request) {
        return reader->removeTask(request);
    });
    options.routes.emplace_back("POST", "/api/tasks", [reader](portus::RequestContext& request) {
        return reader->write(request, "Authentication required", [](auto& connection, auto deadline, const auto& input) {
            auto result = createTask(connection, deadline, input);
            return privateJson(portus::Json::object({{"task", std::move(result.task)}}), result.created ? 201 : 200);
        });
    });
    options.routes.emplace_back("PATCH", "/api/tasks/{id}", [reader](portus::RequestContext& request) {
        return reader->write(request, "Authentication required", [&](auto& connection, auto deadline, const auto& input) {
            const auto& id = request.params.at("id").as_string();
            if (id.empty() || id.contains('\0')) throw WriteError("Task not found", 404);
            return privateJson(portus::Json::object({{"task", patchTask(connection, deadline, id, input)}}));
        });
    });
    options.routes.emplace_back("PATCH", "/api/tasks/{id}/lane", [reader](portus::RequestContext& request) {
        return reader->write(request, "Authentication required", [&](auto& connection, auto deadline, const auto& input) {
            const auto& id = request.params.at("id").as_string();
            return privateJson(portus::Json::object({{"task", changeTaskLane(connection, deadline, id, input)}}));
        }, "Invalid JSON body");
    });
    addSprintWriteRoutes(options, reader);
}
}
