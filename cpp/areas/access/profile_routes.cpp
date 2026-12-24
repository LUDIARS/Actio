// Domain: identity-access
// /api/profile. Profiles live in Cernere; the roles a person holds in a group live here.
#include <set>
#include "actio/access/cernere.hpp"
#include "actio/access/guards.hpp"
#include "all_rows.hpp"
#include "portus/id.hpp"
#include "portus/postgres_transaction.hpp"
#include "portus/util.hpp"
#include "routes.hpp"

namespace actio::access {
namespace {
using portus::Json;

const std::string& signedIn(const HttpCall& call) {
    if (call.principal.anonymous()) throw HttpReject(401, "Unauthorized");
    return call.principal.id;
}

template<class Work>
Json fromCernere(Work work) {
    try {
        return work();
    } catch (const CernereError& error) {
        throw HttpReject(502, error.what());
    }
}

// Rows in the order they were written, as Node reads them back without an ORDER BY.
Json readRoles(HttpCall& call, std::string_view condition, std::vector<portus::DbText> params, bool withUser = false) {
    const auto sql = "SELECT id, user_id, group_id, role_name FROM user_project_roles WHERE " + std::string(condition)
        + " ORDER BY created_at, ctid";
    auto roles = Json::array();
    for (const auto& row : readAllRows(call.db(), call.deadline, sql, std::move(params), shortRows)) {
        auto role = Json::object({{"id", row.at(0).value()}});
        if (withUser) role.set("userId", row.at(1).value());
        role.set("groupId", row.at(2).value());
        role.set("roleName", row.at(3).value());
        roles.push_back(std::move(role));
    }
    return roles;
}

portus::Reply showProfile(HttpCall& call) {
    const auto& user = signedIn(call);
    const auto profile = fromCernere([&] { return fetchProfile(call.services, user); });
    return privateJson(Json::object({
        {"profile", pick(profile, {{"userId", "id"}, {"name", "login"}, {"displayName", "displayName"}, {"email", "email"},
                                   {"avatarUrl", "avatarUrl"}, {"role", "role"}, {"bio", "bio"}, {"roleTitle", "roleTitle"},
                                   {"expertise", "expertise"}, {"hobbies", "hobbies"}})},
        {"projectRoles", readRoles(call, "user_id = $1", {user})}}));
}

portus::Reply changeProfile(HttpCall& call) {
    const auto& user = signedIn(call);
    const auto& changes = call.body();
    const auto profile = fromCernere([&] { return updateProfile(call.services, user, changes); });
    return privateJson(Json::object({
        {"message", "プロフィールを更新しました"},
        {"profile", pick(profile, {{"userId", "id"}, {"displayName", "displayName"}, {"bio", "bio"},
                                   {"avatarUrl", "avatarUrl"}, {"roleTitle", "roleTitle"}, {"expertise", "expertise"},
                                   {"hobbies", "hobbies"}})}}));
}

std::vector<std::string> readRoleNames(const Json& body) {
    const auto& roles = body.at("roles");
    if (roles.is_null()) return {};
    if (!roles.is_array()) throw HttpReject(400, "roles must be an array of strings");
    std::vector<std::string> names;
    std::set<std::string> seen;
    for (const auto& role : roles.items()) {
        if (!role.is_string() || role.as_string().contains('\0')) throw HttpReject(400, "roles must be an array of strings");
        const std::string name(portus::trim(role.as_string()));
        if (name.empty()) continue;
        if (!seen.insert(name).second) throw HttpReject(400, "roles must not repeat a name");
        names.push_back(name);
    }
    return names;
}

void requireGroupMember(HttpCall& call, const std::string& group, const std::string& user) {
    if (call.db().query({"SELECT 1 FROM group_members WHERE group_id = $1 AND user_id = $2 LIMIT 1", {group, user}, 1},
                        call.deadline).empty())
        throw HttpReject(403, "このグループのメンバーではありません");
}

// Another person's roles show only the groups both belong to.
portus::Reply showUserRoles(HttpCall& call) {
    const auto& reader = signedIn(call);
    const auto user = call.param("id");
    const auto roles = user == reader || localOwnerOrAdmin(call)
        ? readRoles(call, "user_id = $1", {user})
        : readRoles(call, "user_id = $1 AND group_id IN (SELECT group_id FROM group_members WHERE user_id = $2)", {user, reader});
    return privateJson(Json::object({{"profile", Json::object({{"userId", user}})}, {"projectRoles", roles}}));
}

portus::Reply showGroupRoles(HttpCall& call) {
    const auto& reader = signedIn(call);
    const auto group = call.param("groupId");
    if (!localOwnerOrAdmin(call)) requireGroupMember(call, group, reader);
    return privateJson(Json::object({{"roles", readRoles(call, "group_id = $1", {group}, true)}}));
}

portus::Reply changeRoles(HttpCall& call) {
    const auto& user = signedIn(call);
    const auto group = call.param("groupId");
    requireGroupMember(call, group, user);
    const auto names = readRoleNames(call.body());
    portus::run_postgres_transaction(call.db(), call.deadline, {}, [&](portus::PostgresTransaction& transaction) {
        auto& connection = transaction.connection();
        connection.query({"DELETE FROM user_project_roles WHERE user_id = $1 AND group_id = $2", {user, group}, 0},
                         call.deadline);
        for (const auto& name : names) {
            const auto id = portus::uuidv4();
            connection.query({"INSERT INTO user_project_roles (id, user_id, group_id, role_name, created_at, updated_at) "
                              "VALUES ($1, $2, $3, $4, statement_timestamp() AT TIME ZONE 'UTC', "
                              "statement_timestamp() AT TIME ZONE 'UTC')", {id, user, group, name}, 0}, call.deadline);
        }
    });
    return privateJson(Json::object({{"message", "プロジェクトロールを更新しました"},
                                     {"roles", readRoles(call, "user_id = $1 AND group_id = $2", {user, group})}}));
}
}

void addProfileRoutes(Area& area) {
    area.route("GET", "/api/profile/me", Guard::open(), showProfile, cernereRoute);
    area.route("PUT", "/api/profile/me", Guard::open(), changeProfile, cernereRoute);
    area.route("GET", "/api/profile/users/{id}", Guard::open(), showUserRoles);
    area.route("GET", "/api/profile/me/roles", Guard::open(), [](HttpCall& call) {
        return privateJson(Json::object({{"roles", readRoles(call, "user_id = $1", {signedIn(call)})}}));
    });
    area.route("PUT", "/api/profile/me/roles/{groupId}", Guard::open(), changeRoles);
    area.route("GET", "/api/profile/groups/{groupId}/roles", Guard::open(), showGroupRoles);
}
}
