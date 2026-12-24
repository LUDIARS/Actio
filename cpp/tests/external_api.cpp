// Domain: external-api
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#include "actio/external_routes.hpp"
#include "bcrypt_verify.hpp"
#include "actio/numeric.hpp"

namespace {
using portus::Json;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

// bcryptjs 3.0.3 hashes of this secret (cost 4 and 5 keep the test fast; cost 10 is what Node writes).
// The secret is the pattern "9f3c" repeated 16 times, built at run time: it is a fixed test vector, not a credential.
const std::string secret = [] {
    std::string pattern;
    for (int i = 0; i < 16; ++i) pattern += "9f3c";
    return pattern;
}();
constexpr const char* hash_2a_04 = "$2a$04$ABCDEFGHIJKLMNOPQRSTUupwqZNG6h9sGc/Q62Hm1aHwhEsPNU4nC";
constexpr const char* hash_2b_05 = "$2b$05$0123456789./ABCDEFGHIer5R/mvL5v2l4VboXXWuvGP9fQ3aUN5.";
constexpr const char* hash_2b_10 = "$2b$10$abcdefghijklmnopqrstuu66hvQo1lbqfIgWY9e4DeklDGfas0weq";

Json text(const portus::DbText& value) { return value ? Json(std::string(*value)) : Json(); }
Json number(const portus::DbText& value) { return value ? Json(actio::requireNumber<double>(*value)) : Json(); }
bool flag(const portus::DbText& value) { return value == "true"; }
std::string owned(const portus::DbText& value) { return std::string(value.value()); }

// Holds API clients, personal events, plans, my plans and reminders, and checks the SQL each route sends.
struct FixturePool final : portus::DbPool {
    int acquired = 0;
    int lastUsed = 0;
    int clock = 0;
    std::map<std::string, Json> clients;
    std::map<std::string, Json> events;
    std::map<std::string, Json> plans;
    std::map<std::string, Json> myPlans;
    std::vector<Json> reminders;

    std::string stamp() { return "2026-11-27T00:00:" + std::to_string(10 + clock++) + ".000Z"; }

    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(FixturePool& pool) : pool_(pool) {}
        void begin(portus::DbDeadline) override {}
        void commit(portus::DbDeadline) override {}
        void rollback(portus::DbDeadline) override {}

    private:
        FixturePool& pool_;

        static void emit(const Json& row, portus::DbResult& result) { result.append({row.dump()}); }

        static Json listed(const Json& event) {
            Json out = Json::object();
            for (const auto& [key, value] : event.members())
                if (key != "userId" && key != "planId") out.set(key, value);
            return out;
        }

        bool owns(const std::map<std::string, Json>& rows, const portus::DbQuery& query) const {
            const auto found = rows.find(owned(query.params.at(0)));
            return found != rows.end() && found->second.at("userId") == text(query.params.at(1));
        }

        void client(const portus::DbQuery& query, portus::DbResult& result) const {
            const auto found = pool_.clients.find(owned(query.params.at(0)));
            if (found != pool_.clients.end()) emit(found->second, result);
        }

        void insertEvent(const portus::DbQuery& query, portus::DbResult& result) {
            const auto& params = query.params;
            require(params.size() == 11 && query.sql.contains("WHERE NOT EXISTS"), "slot check must guard the insert");
            for (const auto& [id, event] : pool_.events) {
                if (event.at("userId") == text(params.at(1)) && event.at("day") == number(params.at(4))
                    && event.at("period") == number(params.at(5))) return;
            }
            const auto now = pool_.stamp();
            const Json event = Json::object({
                {"id", text(params.at(0))}, {"userId", text(params.at(1))}, {"title", text(params.at(2))},
                {"description", text(params.at(3))}, {"day", number(params.at(4))}, {"period", number(params.at(5))},
                {"duration", number(params.at(6))}, {"startTime", text(params.at(7))}, {"endTime", text(params.at(8))},
                {"eventType", text(params.at(9))}, {"planId", Json()}, {"isPrivate", flag(params.at(10))},
                {"createdAt", now}, {"updatedAt", now}});
            pool_.events[owned(params.at(0))] = event;
            emit(event, result);
        }

        // Decode one bound update value by its column position: is_private, the integers, then text.
        static Json decoded(std::size_t column, const portus::DbText& value) {
            if (column == 8) return Json(flag(value));
            if (column >= 2 && column <= 4) return number(value);
            return text(value);
        }

        void updateEvent(const portus::DbQuery& query, portus::DbResult& result) {
            const auto& params = query.params;
            require(params.size() == 20 && query.sql.contains("updated_at = statement_timestamp()"),
                "update must bind nine flagged columns and move updatedAt");
            if (!owns(pool_.events, query)) return;
            auto& event = pool_.events[owned(params.at(0))];
            const char* keys[] = {"title", "description", "day", "period", "duration", "startTime", "endTime",
                                  "eventType", "isPrivate"};
            for (std::size_t i = 0; i < 9; ++i) {
                if (!flag(params.at(2 + i * 2))) continue;
                const auto& value = params.at(3 + i * 2);
                event.set(keys[i], decoded(i, value));
            }
            event.set("updatedAt", pool_.stamp());
            emit(event, result);
        }

        void insertPlan(const portus::DbQuery& query, portus::DbResult& result) {
            const auto& params = query.params;
            require(params.size() == 9, "wrong plan insert");
            const auto now = pool_.stamp();
            const Json plan = Json::object({
                {"id", text(params.at(0))}, {"userId", text(params.at(1))}, {"name", text(params.at(2))},
                {"description", text(params.at(3))}, {"days", Json::parse(owned(params.at(4)))},
                {"startPeriod", number(params.at(5))}, {"duration", number(params.at(6))}, {"eventType", text(params.at(7))},
                {"isPrivate", flag(params.at(8))}, {"isActive", true}, {"createdAt", now}, {"updatedAt", now}});
            pool_.plans[owned(params.at(0))] = plan;
            emit(plan, result);
        }

        void insertMyPlan(const portus::DbQuery& query, portus::DbResult& result) {
            const auto& params = query.params;
            require(params.size() == 9, "wrong my plan insert");
            const auto now = pool_.stamp();
            const Json plan = Json::object({
                {"id", text(params.at(0))}, {"userId", text(params.at(1))}, {"groupId", text(params.at(2))},
                {"name", text(params.at(3))}, {"patternType", text(params.at(4))}, {"validFrom", text(params.at(5))},
                {"validUntil", text(params.at(6))}, {"weeklySchedule", Json::parse(owned(params.at(7)))},
                {"isActive", true}, {"priority", number(params.at(8))}, {"createdAt", now}, {"updatedAt", now}});
            pool_.myPlans[owned(params.at(0))] = plan;
            emit(plan, result);
        }

        // The CTE deletes the plan and the events generated from it in one statement.
        void deletePlan(const portus::DbQuery& query, portus::DbResult& result) {
            auto& rows = query.sql.contains("DELETE FROM my_plans") ? pool_.myPlans : pool_.plans;
            require(query.sql.contains("plan_id IN (SELECT id FROM plan)"), "events must be removed with the plan");
            if (!owns(rows, query)) return;
            const auto id = owned(query.params.at(0));
            rows.erase(id);
            std::erase_if(pool_.events, [&](const auto& entry) { return entry.second.at("planId") == Json(id); });
            result.append({id});
        }

        void listMyPlans(const portus::DbQuery& query, portus::DbResult& result) const {
            require(query.sql.contains("ORDER BY (pattern_type = 'special') DESC, priority DESC"),
                "my plans must keep Node's order");
            std::vector<Json> rows;
            for (const auto& [id, plan] : pool_.myPlans)
                if (plan.at("userId") == text(query.params.at(0))) rows.push_back(plan);
            std::ranges::stable_sort(rows, [](const Json& a, const Json& b) {
                const bool sa = a.at("patternType") == Json("special");
                const bool sb = b.at("patternType") == Json("special");
                if (sa != sb) return sa;
                return a.at("priority").as_number() > b.at("priority").as_number();
            });
            for (const auto& row : rows) emit(row, result);
        }

        void listReminders(const portus::DbQuery& query, portus::DbResult& result) const {
            const bool pending = query.sql.contains("AND status = 'pending' ORDER BY remind_at, id");
            require(pending || query.sql.contains("ORDER BY remind_at DESC, id"), "reminder order missing");
            std::vector<Json> rows;
            for (const auto& reminder : pool_.reminders) {
                if (reminder.at("userId") != text(query.params.at(0))) continue;
                if (pending && reminder.at("status") != Json("pending")) continue;
                rows.push_back(reminder);
            }
            std::ranges::sort(rows, [pending](const Json& a, const Json& b) {
                return pending ? a.at("remindAt").as_string() < b.at("remindAt").as_string()
                               : a.at("remindAt").as_string() > b.at("remindAt").as_string();
            });
            for (const auto& row : rows) emit(row, result);
        }

        template<class Rows>
        void listOwned(const Rows& rows, const portus::DbQuery& query, portus::DbResult& result, bool project) const {
            require(query.sql.contains("ORDER BY created_at, id LIMIT ")
                || query.sql.contains("ORDER BY (pattern_type = 'special') DESC, priority DESC, created_at, id LIMIT "),
                "listing must keep a stable order");
            for (const auto& [id, row] : rows)
                if (row.at("userId") == text(query.params.at(0))) emit(project ? listed(row) : row, result);
        }

        bool read(const portus::DbQuery& query, portus::DbResult& result) {
            const auto& sql = query.sql;
            if (sql.starts_with("UPDATE api_clients")) {
                ++pool_.lastUsed;
            } else if (sql.contains("FROM api_clients WHERE client_id = $1")) {
                client(query, result);
            } else if (sql.starts_with("SELECT 1 FROM personal_events")) {
                if (owns(pool_.events, query)) result.append({"1"});
            } else if (sql.contains("FROM personal_events WHERE user_id = $1")) {
                listOwned(pool_.events, query, result, true);
            } else if (sql.starts_with("SELECT ")
                       && sql.contains("FROM personal_events WHERE id = $1 AND user_id = $2")) {
                // The DELETE in deleteCalendarEvent has the same WHERE clause; only the detail read is answered here.
                if (owns(pool_.events, query)) emit(pool_.events.at(owned(query.params.at(0))), result);
            } else if (sql.contains("FROM plans WHERE user_id = $1")) {
                listOwned(pool_.plans, query, result, false);
            } else if (sql.contains("FROM my_plans WHERE user_id = $1")) {
                listMyPlans(query, result);
            } else if (sql.contains("FROM reminders")) {
                listReminders(query, result);
            } else {
                return false;
            }
            return true;
        }

        void execute(const portus::DbQuery& query, portus::DbDeadline deadline, portus::DbResult& result) override {
            require(deadline > std::chrono::steady_clock::now(), "missing query deadline");
            const auto& sql = query.sql;
            if (read(query, result)) return;
            if (sql.contains("INSERT INTO personal_events")) insertEvent(query, result);
            else if (sql.contains("UPDATE personal_events")) updateEvent(query, result);
            else if (sql.starts_with("DELETE FROM personal_events")) {
                if (owns(pool_.events, query)) {
                    pool_.events.erase(owned(query.params.at(0)));
                    result.append({"1"});
                }
            } else if (sql.contains("INSERT INTO plans")) insertPlan(query, result);
            else if (sql.contains("INSERT INTO my_plans")) insertMyPlan(query, result);
            else if (sql.starts_with("WITH plan AS")) deletePlan(query, result);
            else throw std::logic_error("unexpected external query");
        }
    };

    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override {
        ++acquired;
        return std::make_unique<Connection>(*this);
    }
};

Json client(const char* id, const char* user, const char* hash, bool active, Json scopes) {
    return Json::object({{"id", id}, {"userId", user}, {"hash", hash}, {"active", active},
                         {"scopes", std::move(scopes)}});
}

void seed(FixturePool& pool) {
    const auto all = Json::array({"calendar", "reminders", "schedules"});
    pool.clients["scl_u1"] = client("c1", "u1", hash_2a_04, true, all);
    pool.clients["scl_u2"] = client("c2", "u2", hash_2b_05, true, all);
    pool.clients["scl_off"] = client("c3", "u1", hash_2a_04, false, all);
    pool.clients["scl_cal"] = client("c4", "u1", hash_2a_04, true, Json::array({"calendar"}));
    const auto reminder = [](const char* id, const char* user, const char* at, const char* status) {
        return Json::object({{"id", id}, {"userId", user}, {"title", id}, {"description", Json()},
                             {"remindAt", at}, {"repeatRule", "none"}, {"status", status}, {"source", "api"},
                             {"originalText", Json()}, {"createdAt", "2026-11-27T00:00:00.000Z"},
                             {"updatedAt", "2026-11-27T00:00:00.000Z"}});
    };
    pool.reminders = {reminder("r1", "u1", "2026-12-02T09:00:00Z", "pending"),
                      reminder("r2", "u1", "2026-12-01T09:00:00Z", "done"),
                      reminder("r3", "u1", "2026-12-01T08:00:00Z", "pending"),
                      reminder("r4", "u2", "2026-12-01T07:00:00Z", "pending")};
}

struct Caller {
    const portus::Router& router;
    std::string clientId = "scl_u1";
    std::string clientSecret = secret;

    portus::Reply operator()(const char* method, const std::string& url, const char* body = "") const {
        const auto match = router.match(method, url);
        require(match.has_value(), "route missing");
        portus::RequestContext request;
        request.method = method;
        request.path = url.substr(0, url.find('?'));
        request.params = match->params;
        request.query = match->query;
        request.body = body;
        request.remote_addr = "127.0.0.1";
        request.headers.add("Host", "127.0.0.1:17880");
        if (!clientId.empty()) request.headers.add("X-API-Client-ID", clientId);
        if (!clientSecret.empty()) request.headers.add("X-API-Client-Secret", clientSecret);
        return match->def->handler(request);
    }
};

Json body(const portus::Reply& reply) { return Json::parse(reply.body); }

bool rejects(const portus::Reply& reply, int status, const char* message) {
    return reply.status == status && body(reply).at("error") == message;
}

void checkBcrypt() {
    require(actio::verifyBcrypt(secret, hash_2a_04) && actio::verifyBcrypt(secret, hash_2b_05)
        && actio::verifyBcrypt(secret, hash_2b_10), "bcryptjs hashes must verify");
    require(actio::verifyBcrypt("", "$2b$04$abcdefghijklmnopqrstuubyCG3zY1GIXMyxfivm.ClDiInHzxjiq"),
        "empty secret hash must verify");
    // bcrypt keeps 72 bytes, so the 73rd character does not change the result.
    const std::string longHash = "$2b$04$abcdefghijklmnopqrstuubzadhGtS2zEF.gu0yd0opP6cVzb.e0i";
    require(actio::verifyBcrypt(std::string(80, 'x'), longHash)
        && actio::verifyBcrypt(std::string(72, 'x') + "y", longHash)
        && !actio::verifyBcrypt(std::string(71, 'x') + "y", longHash), "72-byte key limit differs from bcryptjs");
}

void checkBcryptRejects() {
    std::string flipped = hash_2a_04;
    flipped.back() = flipped.back() == 'C' ? 'D' : 'C';
    std::string shortHash(hash_2a_04);
    shortHash.pop_back();
    std::string expensive(hash_2a_04);
    expensive.replace(4, 2, "31");
    std::string strayBits(hash_2a_04);
    strayBits[28] = 'v';
    require(!actio::verifyBcrypt(std::string(secret) + "0", hash_2a_04) && !actio::verifyBcrypt(secret, flipped)
        && !actio::verifyBcrypt(secret, shortHash) && !actio::verifyBcrypt(secret, expensive)
        && !actio::verifyBcrypt(secret, "$2x$04$ABCDEFGHIJKLMNOPQRSTUupwqZNG6h9sGc/Q62Hm1aHwhEsPNU4nC")
        && !actio::verifyBcrypt(secret, strayBits), "mismatched or malformed hash accepted");
}

void checkAuthentication(const portus::Router& router, FixturePool& pool) {
    Caller anonymous{router, "", ""};
    const auto missing = anonymous("GET", "/api/external/calendar/events");
    require(missing.status == 401 && body(missing).at("error") == "Authentication required"
        && body(missing).at("message") == "X-API-Client-ID and X-API-Client-Secret headers are required"
        && pool.acquired == 0, "missing credentials must answer 401 before the database");
    require(rejects(Caller{router, "scl_u1", ""}("POST", "/api/external/schedules/plans", "not json"), 401,
                    "Authentication required") && pool.acquired == 0, "a missing secret reached the database");

    require(rejects(Caller{router, "scl_none"}("GET", "/api/external/calendar/events"), 401, "Invalid credentials"),
        "unknown client accepted");
    // Node rejects a disabled client before it compares the secret.
    require(rejects(Caller{router, "scl_off", "wrong"}("GET", "/api/external/calendar/events"), 403,
                    "API client is disabled"), "disabled client must answer 403 first");
    require(rejects(Caller{router, "scl_u1", "wrong"}("POST", "/api/external/calendar/events", "not json"), 401,
                    "Invalid credentials"), "wrong secret must answer 401 before the body");
    const auto scope = Caller{router, "scl_cal"}("POST", "/api/external/schedules/plans", "not json");
    const auto denied = body(scope);
    require(scope.status == 403 && denied.at("error") == "Insufficient scope"
        && denied.at("message") == "Required scope: schedules"
        && denied.at("requiredScopes") == Json::array({"schedules"})
        && denied.at("grantedScopes") == Json::array({"calendar"}), "scope rejection differs from Node");
    require(pool.lastUsed == 0, "a rejected client recorded its last use");
    require(Caller{router, "scl_cal"}("GET", "/api/external/calendar/events").status == 200 && pool.lastUsed == 1,
        "an accepted client must record its last use");
}

std::string checkCalendarCreate(const Caller& call, FixturePool& pool) {
    const auto path = "/api/external/calendar/events";
    require(rejects(call("POST", path, "not json"), 400, "invalid_json")
        && rejects(call("POST", path, R"({"day":1,"period":2})"), 400, "title, day, period are required")
        && rejects(call("POST", path, R"({"title":"","day":1,"period":2})"), 400, "title, day, period are required")
        && rejects(call("POST", path, R"({"title":"会議","period":2})"), 400, "title, day, period are required")
        && rejects(call("POST", path, R"({"title":"会議","day":7,"period":2})"), 400, "day must be 0-6")
        && rejects(call("POST", path, R"({"title":"会議","day":1,"period":11})"), 400, "period must be 0-10")
        && rejects(call("POST", path, R"({"title":"会議","day":1.5,"period":2})"), 400, "day must be 0-6")
        && rejects(call("POST", path, R"({"title":"会議","day":1,"period":2,"isPrivate":"no"})"), 400,
                   "isPrivate must be a boolean"), "invalid event accepted");
    require(pool.events.empty(), "rejected event written");
    const auto created = call("POST", path, R"({"title":"会議","day":1,"period":2,"description":"","duration":0})");
    const auto event = body(created).at("event");
    require(created.status == 201 && event.at("userId") == "u1" && event.at("description").is_null()
        && event.at("duration") == 1.0 && event.at("eventType") == "personal" && event.at("isPrivate") == true
        && event.at("startTime").is_null() && event.at("planId").is_null() && event.members().size() == 14,
        "event defaults differ from Node");
    require(rejects(call("POST", path, R"({"title":"重複","day":1,"period":2})"), 409, "Slot already occupied"),
        "occupied slot accepted");
    const auto timed = call("POST", path, R"({"title":"講義","day":0,"period":10,"startTime":"09:00",)"
        R"("endTime":"10:30","eventType":"school_event","isPrivate":false,"duration":2})");
    const auto second = body(timed).at("event");
    require(timed.status == 201 && second.at("startTime") == "09:00" && second.at("isPrivate") == false
        && second.at("duration") == 2.0 && second.at("eventType") == "school_event", "submitted fields lost");
    return event.at("id").as_string();
}

void checkCalendarChanges(const portus::Router& router, const Caller& call, FixturePool& pool, const std::string& id) {
    const auto list = body(call("GET", "/api/external/calendar/events")).at("events").items();
    require(list.size() == 2 && list.front().members().size() == 12 && !list.front().find("userId"),
        "list must use Node's 12 fields");
    const Caller other{router, "scl_u2"};
    const auto path = "/api/external/calendar/events/" + id;
    require(rejects(other("GET", path), 404, "Event not found")
        && body(other("GET", "/api/external/calendar/events")).at("events").items().empty(),
        "another user's key reached the event");
    require(body(call("GET", path)).at("event").at("id") == id, "event detail missing");

    require(rejects(other("PUT", path, "not json"), 404, "Event not found"),
        "a foreign event must answer 404 before the body");
    require(rejects(call("PUT", path, R"({"title":null})"), 400, "title must be a string")
        && rejects(call("PUT", path, R"({"day":null})"), 400, "day must be 0-6")
        && rejects(call("PUT", path, R"({"day":9})"), 400, "day must be 0-6")
        && rejects(call("PUT", path, R"({"period":-1})"), 400, "period must be 0-10"), "NOT NULL column cleared");
    const auto before = pool.events.at(id).at("updatedAt");
    const auto updated = call("PUT", path, R"({"description":null,"day":6,"endTime":"","isPrivate":false})");
    const auto event = body(updated).at("event");
    require(updated.status == 200 && event.at("title") == "会議" && event.at("day") == 6.0
        && event.at("endTime") == "" && event.at("isPrivate") == false && event.at("period") == 2.0
        && event.at("updatedAt") != before, "update must set only the submitted fields and move updatedAt");

    require(rejects(other("DELETE", path), 404, "Event not found"), "another user deleted the event");
    const auto removed = call("DELETE", path);
    require(removed.status == 200 && body(removed) == Json::object({{"message", "Event deleted"}})
        && !pool.events.contains(id) && rejects(call("DELETE", path), 404, "Event not found"), "event not removed");
}

void checkPlans(const Caller& call, FixturePool& pool) {
    const auto path = "/api/external/schedules/plans";
    require(rejects(call("POST", path, R"({"name":"週次","days":[],"startPeriod":1})"), 400,
                    "name, days, startPeriod are required")
        && rejects(call("POST", path, R"({"name":"週次","days":[1]})"), 400, "name, days, startPeriod are required")
        && rejects(call("POST", path, R"({"name":"週次","days":[1,7],"startPeriod":1})"), 400,
                   "days must contain values 0-6")
        && rejects(call("POST", path, R"({"name":"週次","days":"12","startPeriod":1})"), 400,
                   "days must contain values 0-6")
        && rejects(call("POST", path, R"({"name":"週次","days":[1],"startPeriod":11})"), 400,
                   "startPeriod must be 0-10"), "invalid plan accepted");
    const auto created = call("POST", path, R"({"name":"週次","days":[0,2,4],"startPeriod":3})");
    const auto plan = body(created).at("plan");
    require(created.status == 201 && plan.at("days") == Json::array({0, 2, 4}) && plan.at("duration") == 1.0
        && plan.at("eventType") == "personal" && plan.at("isPrivate") == true && plan.at("isActive") == true
        && plan.at("description").is_null(), "plan defaults differ from Node");
    require(body(call("GET", path)).at("plans").items().size() == 1, "plan not listed");

    const auto id = plan.at("id").as_string();
    auto generated = pool.events.begin()->second;
    generated.set("id", "generated");
    generated.set("planId", id);
    pool.events["generated"] = generated;
    require(rejects(Caller{call.router, "scl_u2"}("DELETE", path + std::string("/") + id), 404, "Plan not found"),
        "another user deleted the plan");
    const auto removed = call("DELETE", path + std::string("/") + id);
    require(removed.status == 200 && body(removed).at("message") == "Plan and associated events deleted"
        && !pool.plans.contains(id) && !pool.events.contains("generated") && pool.events.size() == 1,
        "plan removal must take only its generated events");
}

void checkMyPlans(const Caller& call, FixturePool& pool) {
    const auto path = "/api/external/schedules/myplans";
    require(rejects(call("POST", path, R"({"patternType":"special"})"), 400, "name is required")
        && rejects(call("POST", path, R"({"name":"夏","weeklySchedule":[]})"), 400,
                   "weeklySchedule must be an object"), "invalid my plan accepted");
    const auto basic = body(call("POST", path, R"({"name":"通常","validFrom":""})")).at("plan");
    require(basic.at("patternType") == "basic" && basic.at("priority") == 0.0 && basic.at("validFrom").is_null()
        && basic.at("weeklySchedule") == Json::object() && basic.at("groupId").is_null(), "basic defaults differ");
    const auto special = call("POST", path, R"({"name":"夏期","patternType":"special","groupId":"g1",)"
        R"("weeklySchedule":{"0":[{"startTime":"09:00","endTime":"10:00","title":"講習"}]}})");
    const auto plan = body(special).at("plan");
    require(special.status == 201 && plan.at("priority") == 10.0 && plan.at("groupId") == "g1"
        && plan.at("weeklySchedule").at("0").items().size() == 1, "special plan differs from Node");
    const auto listed = body(call("GET", path)).at("plans").items();
    require(listed.size() == 2 && listed.front().at("patternType") == "special", "special plans must come first");
    const auto id = plan.at("id").as_string();
    const auto removed = call("DELETE", path + std::string("/") + id);
    require(removed.status == 200 && body(removed).at("message") == "MyPlan and associated events deleted"
        && !pool.myPlans.contains(id) && rejects(call("DELETE", path + std::string("/") + id), 404,
                                                 "MyPlan not found"), "my plan not removed");
}

void checkReminders(const Caller& call) {
    const auto pending = body(call("GET", "/api/external/reminders/reminders?status=pending")).at("reminders").items();
    require(pending.size() == 2 && pending.at(0).at("id") == "r3" && pending.at(1).at("id") == "r1",
        "pending reminders must ascend by remindAt");
    const auto all = body(call("GET", "/api/external/reminders/reminders")).at("reminders").items();
    require(all.size() == 3 && all.at(0).at("id") == "r1" && all.at(2).at("id") == "r3",
        "all reminders must descend by remindAt");
}
}

int main() try {
    checkBcrypt();
    checkBcryptRejects();
    auto pool = std::make_shared<FixturePool>();
    seed(*pool);
    portus::HttpServerOptions options;
    actio::addExternalScheduleRoutes(options, pool);
    const portus::Router router(std::move(options.routes));
    checkAuthentication(router, *pool);

    const Caller call{router};
    const auto id = checkCalendarCreate(call, *pool);
    checkCalendarChanges(router, call, *pool, id);
    checkPlans(call, *pool);
    checkMyPlans(call, *pool);
    checkReminders(call);

    portus::HttpServerOptions offline;
    actio::addExternalScheduleRoutes(offline, nullptr);
    const portus::Router unavailable(std::move(offline.routes));
    require(rejects(Caller{unavailable}("GET", "/api/external/calendar/events"), 503, "Database unavailable")
        && Caller{unavailable, "", ""}("GET", "/api/external/calendar/events").status == 401,
        "without a pool the key routes must answer 503 after the header check");
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
