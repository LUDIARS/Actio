// Domain: service-link
#include "operations.hpp"

namespace actio::wire {
namespace {
constexpr std::string_view readTasks = "actio-task:read";
constexpr std::string_view writeTasks = "actio-task:write";
constexpr std::string_view readTeams = "actio-team:read";
constexpr std::string_view readChat = "actio-chat:read";

std::vector<Param> listFilters() {
    std::vector<Param> filters;
    for (const auto* name : {"scope", "team_id", "groupId", "project", "sprint_id", "pluginId", "assignee", "status", "kind",
                             "lane", "executor_type", "q", "category", "updated_since", "due_after", "dueBefore", "sort",
                             "limit", "cursor", "include", "format", "view"})
        filters.push_back({name, Place::Query});
    return filters;
}
}

const std::vector<Operation>& operations() {
    static const std::vector<Operation> all{
        {0x0a01, "auth.me", "GET", "/api/auth/me", readTeams, {}},
        {0x0a02, "team.list", "GET", "/api/teams", readTeams, {}},
        {0x0a03, "project.list", "GET", "/api/projects/cc", readTeams, {}},
        {0x0a10, "task.list", "GET", "/api/tasks", readTasks, listFilters()},
        {0x0a11, "task.read", "GET", "/api/tasks/{id}", readTasks, {{"id", Place::Path}}},
        {0x0a12, "task.create", "POST", "/api/tasks", writeTasks, {{"task", Place::Body}}, true},
        {0x0a13, "task.update", "PATCH", "/api/tasks/{id}", writeTasks, {{"id", Place::Path}, {"changes", Place::Body}}},
        {0x0a14, "task.delete", "DELETE", "/api/tasks/{id}", writeTasks, {{"id", Place::Path}}},
        {0x0a18, "task.category.list", "GET", "/api/tasks/categories", readTasks, {}},
        {0x0a19, "task.category.register", "POST", "/api/tasks/categories", writeTasks, {{"name", Place::Field}}},
        {0x0a1a, "task.category.unregister", "DELETE", "/api/tasks/categories/{name}", writeTasks, {{"name", Place::Path}}},
        {0x0a20, "chat.command.admit", "POST", "/api/chat/commands/access", readChat,
         {{"guildId", Place::Field}, {"channelId", Place::Field}}, false, "ACTIO_CHAT_SHARED_SECRET"},
    };
    return all;
}
}
