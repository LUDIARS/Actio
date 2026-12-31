// Domain: identity-access
// The admission checks other areas call: API keys, the decider of a service request, and who counts as a person.
#include <cstdio>
#include <map>
#include <stdexcept>
#include "actio/access/guards.hpp"
#include "actio/access/task_view.hpp"
#include "contracts/can_view_task_contract.hpp"
#include "contracts/human_team_role_contract.hpp"
#include "team_role.hpp"

namespace {
using portus::Json;
namespace access = actio::access;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

// bcryptjs 3.0.3, cost 4, of the pattern "9f3c" repeated 16 times: a fixed test vector, not a credential.
constexpr const char* hash = "$2a$04$ABCDEFGHIJKLMNOPQRSTUupwqZNG6h9sGc/Q62Hm1aHwhEsPNU4nC";
std::string testSecret() {
    std::string pattern;
    for (int i = 0; i < 16; ++i) pattern += "9f3c";
    return pattern;
}

struct FixturePool final : portus::DbPool {
    int leases = 0;
    int lastUsed = 0;
    std::map<std::string, Json> clients;
    std::map<std::string, std::string> roles;  // "team/user" to role

    class Connection final : public portus::DbConnection {
    public:
        explicit Connection(FixturePool& pool) : pool_(pool) {}
        void begin(portus::DbDeadline) override {}
        void commit(portus::DbDeadline) override {}
        void rollback(portus::DbDeadline) override {}

    private:
        FixturePool& pool_;
        void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult& result) override {
            if (query.sql.contains("FROM api_clients")) {
                const auto found = pool_.clients.find(std::string(*query.params.at(0)));
                if (found != pool_.clients.end()) result.append({found->second.dump()});
            } else if (query.sql.contains("UPDATE api_clients")) {
                require(query.params.at(0) == "row-1", "last use recorded for another row");
                ++pool_.lastUsed;
            } else if (query.sql.contains("SELECT role FROM team_members")) {
                const auto found = pool_.roles.find(std::string(*query.params.at(0)) + '/' + std::string(*query.params.at(1)));
                if (found != pool_.roles.end()) result.append({found->second});
            } else if (query.sql.contains("SELECT team_id FROM team_members")) {
                const auto suffix = '/' + std::string(*query.params.at(0));
                for (const auto& [key, role] : pool_.roles)
                    if (key.ends_with(suffix)) result.append({key.substr(0, key.size() - suffix.size())});
            }
        }
    };

    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override {
        ++leases;
        return std::make_unique<Connection>(*this);
    }
};

struct Fixture {
    std::shared_ptr<FixturePool> pool = std::make_shared<FixturePool>();
    std::shared_ptr<actio::Services> services = actio::makeServices(false, pool);
    portus::RequestContext request;

    actio::HttpCall call(actio::Principal principal = {}) {
        return {*services, std::move(principal), std::chrono::steady_clock::now() + std::chrono::seconds(5), request};
    }
    void headers(std::initializer_list<std::pair<const char*, std::string>> values) {
        request.headers = {};
        for (const auto& [name, value] : values) request.headers.add(name, value);
    }
};

// The status and body of a rejection, or status 0 when the check admitted the caller.
template<class Check>
std::pair<int, Json> rejection(Check check) {
    try {
        check();
        return {0, {}};
    } catch (const actio::HttpReject& rejected) {
        return {rejected.status, rejected.body};
    }
}

void checkApiClient() {
    Fixture fixture;
    fixture.pool->clients["client"] = Json::object({{"id", "row-1"}, {"userId", "owner"}, {"hash", hash}, {"active", true},
                                                    {"scopes", Json::array({"tasks"})}});
    fixture.pool->clients["disabled"] = Json::object({{"id", "row-2"}, {"userId", "owner"}, {"hash", "unused"},
                                                      {"active", false}, {"scopes", Json::array({"tasks"})}});
    const auto attempt = [&](const char* scope) {
        return rejection([&] {
            auto call = fixture.call();
            access::requireApiClient(call, scope);
        });
    };
    require(attempt("tasks") == std::pair(401, Json::parse(R"({"error":"Authentication required",
        "message":"X-API-Client-ID and X-API-Client-Secret headers are required"})")), "missing headers differ");
    fixture.headers({{"X-API-Client-ID", "client"}});
    require(attempt("tasks").first == 401 && fixture.pool->leases == 0, "database asked without a complete credential");
    fixture.headers({{"X-API-Client-ID", "unknown"}, {"X-API-Client-Secret", testSecret()}});
    require(attempt("tasks") == std::pair(401, Json::parse(R"({"error":"Invalid credentials"})")), "unknown client differs");
    fixture.headers({{"X-API-Client-ID", "disabled"}, {"X-API-Client-Secret", "wrong"}});
    require(attempt("tasks") == std::pair(403, Json::parse(R"({"error":"API client is disabled"})")),
        "a disabled client must be told before its secret is compared");
    fixture.headers({{"X-API-Client-ID", "client"}, {"X-API-Client-Secret", "wrong"}});
    require(attempt("scrum-master") == std::pair(401, Json::parse(R"({"error":"Invalid credentials"})")),
        "a wrong secret must be refused before the scope");
    fixture.headers({{"X-API-Client-ID", "client"}, {"X-API-Client-Secret", testSecret()}});
    require(attempt("scrum-master") == std::pair(403, Json::parse(R"({"error":"Insufficient scope",
        "message":"Required scope: scrum-master","requiredScopes":["scrum-master"],"grantedScopes":["tasks"]})")),
        "missing scope differs");
    require(fixture.pool->lastUsed == 0, "a rejected client counted as used");
    auto call = fixture.call();
    const auto client = access::requireApiClient(call, "tasks");
    require(client.id == "row-1" && client.userId == "owner" && fixture.pool->lastUsed == 1, "admitted client differs");
}

void checkDecider() {
    Fixture fixture;
    fixture.pool->roles = {{"team/lead", "leader"}, {"team/member", "member"}, {"team/ai:helper", "leader"}, {"team/service:concordia", "leader"},
                           {"team/robot", "ai"}, {"other/outsider", "leader"}};
    const auto attempt = [&](const char* user, bool leader) {
        fixture.headers({{"X-Decided-By", user}});
        return rejection([&] {
            auto call = fixture.call();
            require(access::requireDecidedBy(call, "team", leader) == user && !call.teamRole.empty(), "decider differs");
        });
    };
    const std::pair missing(403, Json::parse(R"({"error":"X-Decided-By (Actio user id) is required for service requests"})"));
    const std::pair refused(403, Json::parse(R"({"error":"decided_by user does not hold the required team role"})"));
    require(rejection([&] {
        auto call = fixture.call();
        access::requireDecidedBy(call, "team", false);
    }) == missing && attempt("", false) == missing, "missing decider differs");
    require(attempt("lead", true).first == 0 && attempt("lead", false).first == 0 && attempt("member", false).first == 0,
        "a decider with the role was refused");
    require(attempt("member", true) == refused && attempt("outsider", false) == refused && attempt("nobody", false) == refused,
        "a decider without the role was admitted");
    require(attempt("ai:helper", false) == refused && attempt("robot", false) == refused, "an AI member decided");
    require(attempt("service:concordia", false) == refused, "a service decided");
}

void checkPrincipals() {
    using actio::Access;
    Fixture fixture;
    const auto is = [&](bool (*check)(const actio::Call&), const char* id, const char* role, Access via) {
        return check(fixture.call({id, "", "", role, via}));
    };
    require(is(access::loopbackOrAdmin, "actio-local", "general", Access::Loopback)
        && !is(access::loopbackOrAdmin, "actio-local", "general", Access::CfAccess)
        && is(access::loopbackOrAdmin, "user", "admin", Access::Token)
        && !is(access::loopbackOrAdmin, "user", "general", Access::Token), "loopbackOrAdmin differs");
    require(is(access::localOwnerOrAdmin, "actio-local", "general", Access::CfAccess)
        && !is(access::localOwnerOrAdmin, "service:concordia", "general", Access::Service)
        && is(access::localOwnerOrAdmin, "user", "admin", Access::Token)
        && !is(access::localOwnerOrAdmin, "actio-local", "general", Access::Token), "a claimed owner ID became the owner");
    require(is(access::humanLogin, "user", "general", Access::Token)
        && !is(access::humanLogin, "ai:helper", "general", Access::Token)
        && !is(access::humanLogin, "actio-local", "general", Access::Token)
        && !is(access::humanLogin, "actio-local", "general", Access::Loopback)
        && !is(access::humanLogin, "actio-local", "general", Access::CfAccess)
        && !is(access::humanLogin, "service:concordia", "general", Access::Service)
        && !is(access::humanLogin, "anonymous", "general", Access::Anonymous), "humanLogin differs");
}

void checkTaskView() {
    Fixture fixture;
    fixture.pool->roles = {{"a/user", "member"}, {"b/user", "leader"}, {"c/other", "member"}};
    auto owner = fixture.call({"actio-local", "", "", "general", actio::Access::Loopback});
    auto admin = fixture.call({"root", "", "", "admin", actio::Access::Token});
    require(access::resolveTaskViewer(owner).unrestricted && access::resolveTaskViewer(admin).unrestricted
        && fixture.pool->leases == 0, "owner or administrator is restricted");
    auto call = fixture.call({"user", "", "", "general", actio::Access::Token});
    const auto viewer = access::resolveTaskViewer(call);
    require(!viewer.unrestricted && viewer.teamIds == std::vector<std::string>{"a", "b"}, "memberships differ");
    const auto sees = [&](const char* creator, std::optional<std::string> assignee, std::optional<std::string> team) {
        const bool visible = access::canViewTask(viewer, creator, assignee, team);
        require(actio::contracts::can_view_task.post(visible, viewer, creator, assignee, team), "canViewTask contract broken");
        return visible;
    };
    require(sees("user", {}, {}) && sees("other", "user", {}) && sees("other", {}, "b"), "own task hidden");
    require(!sees("other", {}, {}) && !sees("other", "another", "c"), "unrelated task shown");
}

void checkContracts() {
    for (const auto* user : {"user", "ai:helper", "service:concordia"})
        for (const auto* role : {"leader", "member", "ai", ""})
            require(actio::contracts::human_team_role.post(access::humanTeamRole(user, role), user, role),
                "humanTeamRole contract broken");
    require(!actio::contracts::human_team_role.post("leader", "ai:helper", "leader"), "contract accepts an AI leader");
}
}

int main() try {
    checkApiClient();
    checkDecider();
    checkPrincipals();
    checkTaskView();
    checkContracts();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
