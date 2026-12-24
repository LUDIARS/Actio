// Domain: identity-access
// GET /api/auth/users/list, GET /api/auth/users, PUT /api/auth/users/:id/role.
#include <algorithm>
#include "actio/access/cernere.hpp"
#include "routes.hpp"

namespace actio::access {
namespace {
using portus::Json;
constexpr std::size_t pageSize = 1000;

// $1 is the caller, or NULL for everyone. Without groups the caller sees only themselves, and nobody sees a
// group the caller does not belong to. $2 is the last row of the previous page. Node reads the table without an
// ORDER BY, so the rows come in the order they are stored.
constexpr std::string_view usersSql = R"sql(
    SELECT json_build_object('id', u.id, 'major', u.major,
        'createdAt', to_char(u.created_at, 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"'),
        'groups', (SELECT coalesce(json_agg(json_build_object('id', g.id, 'name', g.name, 'role', m.role)
                       ORDER BY m.joined_at, m.ctid), '[]'::json)
                   FROM group_members m JOIN groups g ON g.id = m.group_id
                   WHERE m.user_id = u.id AND ($1::text IS NULL OR m.group_id IN
                       (SELECT mine.group_id FROM group_members mine WHERE mine.user_id = $1)))),
        u.ctid::text
    FROM users u
    WHERE ($1::text IS NULL OR u.id = $1 OR u.id IN
            (SELECT peer.user_id FROM group_members peer JOIN group_members mine ON mine.group_id = peer.group_id
             WHERE mine.user_id = $1))
        AND ($2::text IS NULL OR u.ctid > $2::text::tid)
    ORDER BY u.ctid LIMIT 1000)sql";

std::vector<Json> readUsers(HttpCall& call, portus::DbText caller) {
    std::vector<Json> users;
    std::optional<std::string> last;
    while (true) {
        const auto rows = call.db().query({usersSql, {caller, last}, pageSize}, call.deadline);
        for (const auto& row : rows) users.push_back(Json::parse(row.at(0).value()));
        if (rows.size() < pageSize) return users;
        last = rows.back().at(1);
    }
}

portus::Reply describe(HttpCall& call, const std::vector<Json>& rows, bool withGroups) {
    call.releaseDb();
    std::vector<std::string> ids;
    for (const auto& row : rows) ids.push_back(row.at("id").as_string());
    const auto known = findUsers(call.services, std::move(ids));
    auto users = Json::array();
    for (const auto& row : rows) {
        const auto& user = known.at(row.at("id").as_string());
        auto entry = Json::object({{"id", row.at("id")}, {"name", user.name}, {"email", user.email}, {"role", user.role},
                                   {"major", row.at("major")}, {"createdAt", row.at("createdAt")}});
        if (withGroups) entry.set("groups", row.at("groups"));
        users.push_back(std::move(entry));
    }
    return privateJson(Json::object({{"users", std::move(users)}}));
}
}

void addUserRoutes(Area& area) {
    area.route("GET", "/api/auth/users/list", Guard::open(), [](HttpCall& call) {
        if (call.principal.anonymous()) throw HttpReject(401, "No token provided");
        const bool all = call.principal.role == "admin";
        return describe(call, readUsers(call, all ? portus::DbText() : portus::DbText(call.principal.id)), true);
    }, cernereRoute);
    area.route("GET", "/api/auth/users", Guard::hasRole("admin"),
        [](HttpCall& call) { return describe(call, readUsers(call, std::nullopt), false); }, cernereRoute);
    area.route("PUT", "/api/auth/users/{id}/role", Guard::hasRole("admin"), [](HttpCall&) -> portus::Reply {
        throw HttpReject(410, "Role management has moved to Cernere. Use the Cernere admin UI to change user roles.");
    });
}
}
