// Domain: group-collaboration
#include "groups.hpp"
#include <algorithm>
#include <array>
#include "group_commands.hpp"
#include "group_events.hpp"
#include "portus/id.hpp"
#include "support.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:4960b4f4 */
#include "contracts/can_manage_group_contract.hpp" /* augur-inject:contract-predicate:d6d9662d */
#include "contracts/change_member_role_contract.hpp" /* augur-inject:contract-predicate:a9d3e892 */
#include "contracts/require_modules_contract.hpp" /* augur-inject:contract-predicate:d90ee2bb */

namespace actio::collab {
namespace {
using portus::Json;

// The modules a group can switch on.
constexpr std::array<std::string_view, 8> selectable_modules{
    "calicula", "pm", "machina", "notification", "voting", "holiday", "facility-booking", "integrations"};

std::optional<std::string> groupName(Session db, std::string_view group) {
    auto rows = db.query("SELECT name FROM groups WHERE id = $1", {group});
    if (rows.empty()) return std::nullopt;
    return std::move(rows.front().at(0));
}

std::string requireGroup(Session db, std::string_view group) {
    auto name = groupName(db, group);
    if (!name) throw WriteError("Group not found", 404);
    return std::move(*name);
}

// False when the user already belongs, even if a concurrent request added the row first.
bool addMember(Session db, std::string_view group, std::string_view user, std::string_view role) {
    const auto id = portus::uuidv4();
    const auto sql = "INSERT INTO group_members(id, group_id, user_id, role, joined_at) VALUES ($1, $2, $3, $4, "
        + std::string(sql_now) + ") ON CONFLICT DO NOTHING RETURNING id";
    return !db.query(sql, {id, group, user, role}).empty();
}

Json readMembers(Session db, std::string_view group) {
    // Node looks names up in columns its repository does not select, so every member reads "Unknown".
    return readList(db, {
        "json_build_object('userId', user_id, 'name', 'Unknown', 'email', '', 'role', role)",
        "group_members WHERE group_id = $1", "joined_at", "id", {std::string(group)}});
}

Json readSchedules(Session db, std::string_view group) {
    return readList(db, {
        "json_build_object('id', id, 'groupId', group_id, 'title', title, 'description', description, 'day', day, "
        "'period', period, 'duration', duration, 'date', date, 'scheduleType', schedule_type, 'createdBy', created_by, "
        "'createdAt', " + isoColumn("created_at") + ")",
        "group_schedules WHERE group_id = $1", "created_at", "id", {std::string(group)}});
}

// Node answers the detail without events when only their table fails.
Json readEvents(Session db, std::string_view group) {
    try {
        return readList(db, {std::string(group_event_document),
            "group_events WHERE group_id = $1", "created_at", "id", {std::string(group)}});
    } catch (const portus::DbRejected&) {
        return Json::array();
    }
}
}

Json listMyGroups(Session db, std::string_view user) {
    return Json::object({{"groups", readList(db, {
        "json_build_object('id', g.id, 'name', g.name, 'description', g.description, 'memberCount', "
        "(SELECT count(*) FROM group_members c WHERE c.group_id = g.id), 'role', m.role, 'createdAt', "
            + isoColumn("g.created_at") + ")",
        "group_members m JOIN groups g ON g.id = m.group_id WHERE m.user_id = $1", "m.joined_at", "m.id",
        {std::string(user)}})}});
}

Json readGroupDetail(Session db, std::string_view group, std::string_view user) {
    auto detail = oneDocument(db.query(
        "SELECT json_build_object('id', id, 'name', name, 'description', description) FROM groups WHERE id = $1",
        {group}));
    if (detail.is_null()) throw WriteError("Group not found", 404);
    if (!memberRole(db, group, user)) throw WriteError("Not a member of this group", 403);
    // The PostgreSQL schema has no enabled_modules column, so Node always reads an empty list.
    detail.set("enabledModules", Json::array());
    detail.set("members", readMembers(db, group));
    detail.set("schedules", readSchedules(db, group));
    detail.set("events", readEvents(db, group));
    return Json::object({{"group", std::move(detail)}});
}

Json listInvitableUsers(Session db) {
    return Json::object({{"users", readList(db, {
        "json_build_object('id', id)", "users WHERE TRUE", "created_at", "id", {}})}});
}

std::optional<std::string> memberRole(Session db, std::string_view group, std::string_view user) {
    auto rows = db.query("SELECT role FROM group_members WHERE group_id = $1 AND user_id = $2", {group, user});
    if (rows.empty()) return std::nullopt;
    return std::move(rows.front().at(0));
}

bool canManageGroup(std::string_view systemRole, const std::optional<std::string>& memberRole) { return ::augur::invoke_observed(::augur::ContractSpec{"C-140", "2a646c41", "areas/collab/groups.cpp:99"}, actio::contracts::can_manage_group, [&]() -> bool { /* augur-inject:contract-wrap:2a646c41 */
    return systemRole == "admin" || memberRole == "owner" || memberRole == "leader";
}, systemRole, memberRole); /* augur-inject:contract-end:2a646c41 */ }

std::string requireManagedGroup(Session db, std::string_view group, std::string_view user, std::string_view systemRole,
                                const char* refusal) {
    auto name = requireGroup(db, group);
    if (!canManageGroup(systemRole, memberRole(db, group, user))) throw WriteError(refusal, 403);
    return name;
}

std::string createGroup(Session db, std::string_view user, const Json& input) {
    if (!truthy(input.at("name"))) throw WriteError("name is required");
    const auto name = textField(input, "name");
    const auto description = truthy(input.at("description")) ? textField(input, "description") : std::nullopt;
    auto id = portus::uuidv4();
    const auto sql = "INSERT INTO groups(id, name, description, created_by, created_at) VALUES ($1, $2, $3, $4, "
        + std::string(sql_now) + ")";
    db.query(sql, {id, *name, description ? portus::DbText(*description) : std::nullopt, user}, 0);
    addMember(db, id, user, "owner");
    return id;
}

std::string joinGroup(Session db, std::string_view group, std::string_view user) {
    auto name = requireGroup(db, group);
    if (!addMember(db, group, user, "member")) throw WriteError("Already a member", 409);
    return name;
}

std::string leaveGroup(Session db, std::string_view group, std::string_view user) {
    if (db.query("DELETE FROM group_members WHERE group_id = $1 AND user_id = $2 RETURNING id",
                 {group, user}).empty())
        throw WriteError("Not a member", 404);
    const auto name = groupName(db, group);
    return name && !name->empty() ? *name : std::string(group);
}

void inviteMember(Session db, std::string_view group, std::string_view target) {
    if (!addMember(db, group, target, "member")) throw WriteError("既にグループのメンバーです", 409);
}

std::string changeMemberRole(Session db, std::string_view group, std::string_view target, const Json& role) { return ::augur::invoke_observed(::augur::ContractSpec{"C-141", "cd8900af", "areas/collab/groups.cpp:140"}, actio::contracts::change_member_role, [&]() -> std::string { /* augur-inject:contract-wrap:cd8900af */
    if (role != Json("leader") && role != Json("member"))
        throw WriteError("role は leader/member のいずれかを指定してください");
    const auto rows = db.query(
        "SELECT role FROM group_members WHERE group_id = $1 AND user_id = $2 FOR UPDATE", {group, target});
    if (rows.empty()) throw WriteError("対象メンバーが見つかりません", 404);
    if (rows.front().at(0) == "owner") throw WriteError("オーナーのロールは変更できません", 403);
    db.query("UPDATE group_members SET role = $3 WHERE group_id = $1 AND user_id = $2",
             {group, target, role.as_string()}, 0);
    return role.as_string();
}, db, group, target, role); /* augur-inject:contract-end:cd8900af */ }

const Json& requireModules(const Json& input) { return ::augur::invoke_observed(::augur::ContractSpec{"C-142", "f4f83ff2", "areas/collab/groups.cpp:152"}, actio::contracts::require_modules, [&]() -> const Json& { /* augur-inject:contract-wrap:f4f83ff2 */
    const auto& modules = input.at("enabledModules");
    if (!modules.is_array()) throw WriteError("enabledModules must be an array");
    auto invalid = Json::array();
    for (const auto& id : modules.items()) {
        if (!id.is_string() || std::ranges::find(selectable_modules, id.as_string()) == selectable_modules.end())
            invalid.push_back(id);
    }
    if (!invalid.items().empty()) throw WriteError("Invalid module IDs: " + jsJoin(invalid));
    return modules;
}, input); /* augur-inject:contract-end:f4f83ff2 */ }

std::vector<std::string> otherMembers(Session db, std::string_view group, std::string_view actor) {
    std::vector<std::string> ids;
    for (const auto& row : db.all("SELECT user_id FROM group_members WHERE group_id = $1", {group}, shortRows))
        ids.push_back(row.at(0).value());
    return groupPushRecipients(ids, actor);
}
}
