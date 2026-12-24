// Domain: service-runtime
#include "actio/area.hpp"
#include "actio/local_owner.hpp"
#include "portus/util.hpp"
#include "write_body.hpp"
#include "write_input.hpp"

namespace actio {
namespace {
using portus::Json;
using Clock = std::chrono::steady_clock;

// The local owner acts as leader of every synced team; anyone else needs a membership. AI members never act.
std::string teamRole(Call& call, std::string_view team) {
    const auto& user = call.principal;
    if (user.role == "admin") return "admin";
    if (user.id.starts_with("ai:")) return {};
    if (user.localOwner())
        return call.db().query({"SELECT 1 FROM team_refs WHERE id = $1", {team}, 1}, call.deadline).empty() ? "" : "leader";
    const auto rows = call.db().query({"SELECT role FROM team_members WHERE team_id = $1 AND user_id = $2",
                                       {team, user.id}, 1}, call.deadline);
    return rows.empty() ? "" : rows.front().at(0).value_or("");
}

void admit(HttpCall& call, const Guard& guard) {
    switch (guard.kind) {
    case Guard::Kind::Open:
        return;
    case Guard::Kind::User:
        if (call.principal.anonymous()) throw HttpReject(401, "Authentication required");
        return;
    case Guard::Kind::Role:
        if (call.principal.role != guard.role) throw HttpReject(403, "Forbidden");
        return;
    case Guard::Kind::TeamMember:
    case Guard::Kind::TeamLeader:
        break;
    }
    const auto team = call.param("teamId");
    if (team.empty()) throw HttpReject(400, "teamId is required");
    if (call.principal.anonymous()) throw HttpReject(403, "Forbidden");
    const auto role = teamRole(call, team);
    const bool leads = role == "leader" || role == "admin";
    if (!leads && (guard.kind == Guard::Kind::TeamLeader || role != "member")) throw HttpReject(403, "Forbidden");
    call.teamRole = role;
}
}

portus::Reply privateJson(const Json& body, int status) {
    return portus::json(body, status, {{"Cache-Control", "no-store"}});
}

portus::DbConnection& Call::db() {
    if (!connection_) {
        if (!services.pool) throw portus::DbDisconnected("database is not configured");
        connection_ = services.pool->acquire(deadline);
        // Idempotent; the anchor lets rows reference the owner. Personal data stays out of the table.
        if (principal.localOwner() && !services.ownerProvisioned.load()) {
            provisionLocalOwner(*connection_, deadline);
            services.ownerProvisioned.store(true);
        }
    }
    return *connection_;
}

const Json& HttpCall::body() {
    if (!body_) {
        // Keep Node's answer for broken JSON apart from the limits parseWriteBody adds to a valid document.
        try {
            if (!portus::utf8_valid(request.body)) throw HttpReject(400, "invalid_json");
            Json::parse(request.body);
        } catch (const portus::JsonError&) {
            throw HttpReject(400, "invalid_json");
        }
        body_ = parseWriteBody(request.body);
    }
    return *body_;
}

Json HttpCall::bodyOrNull() const {
    try {
        return portus::utf8_valid(request.body) ? Json::parse(request.body) : Json();
    } catch (const portus::JsonError&) {
        return {};
    }
}

std::string HttpCall::param(const std::string& name) const {
    const auto& value = request.params.at(name);
    return validString(value) ? value.as_string() : std::string();
}

void Area::route(std::string method, std::string path, Guard guard, HttpHandler handler, RouteOptions options) {
    portus::RouteDef row(std::move(method), std::move(path),
        [services = services_, guard = std::move(guard), handler = std::move(handler), timeout = options.timeout](
            portus::RequestContext& request) {
            try {
                HttpCall call(*services, services->identity->resolve(request), Clock::now() + timeout, request);
                if (!call.principal.anonymous()) request.state.set("userId", call.principal.id);
                admit(call, guard);
                return handler(call);
            } catch (const HttpReject& rejected) {
                return privateJson(rejected.body, rejected.status);
            } catch (const WriteError& invalid) {
                return privateJson(Json::object({{"error", invalid.what()}}), invalid.status);
            } catch (const portus::DbTimeout&) {
                return privateJson(Json::object({{"error", "Database unavailable"}}), 503);
            } catch (const portus::DbDisconnected&) {
                return privateJson(Json::object({{"error", "Database unavailable"}}), 503);
            }
        });
    if (options.maxBodyBytes) row.with_body_limit(*options.maxBodyBytes);
    routes.push_back(std::move(row));
}

void Area::command(std::string module, std::string action, WsHandler handler, std::string role,
                   std::chrono::milliseconds timeout) {
    commands.push_back({std::move(module), std::move(action), std::move(role), std::move(handler), timeout});
}

void Area::every(std::string name, std::chrono::milliseconds interval, JobHandler run, bool runAtStart,
                 std::chrono::milliseconds timeout) {
    jobs.push_back({std::move(name), interval, std::move(run), runAtStart, timeout});
}

void Area::atStart(std::string name, JobHandler run, std::chrono::milliseconds timeout) {
    starts.push_back({std::move(name), {}, std::move(run), true, timeout});
}

void Area::middleware(int order, portus::Middleware middleware) {
    middlewares.emplace_back(order, std::move(middleware));
}

void Area::configure(std::function<void(portus::HttpServerOptions&)> change) { changes.push_back(std::move(change)); }

void Area::rawRoute(portus::RouteDef route) { routes.push_back(std::move(route)); }
}
