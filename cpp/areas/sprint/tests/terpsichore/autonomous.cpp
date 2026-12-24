// Domain: autonomous-sprint
// The two-step permission: what happens when the world changes while Concordia is being asked.
#include <cstdio>
#include "terpsichore/autonomous/control.hpp"
#include "contracts/advance_loop_contract.hpp"
#include "contracts/loop_owner_contract.hpp"
#include "table_pool.hpp"

namespace {
using portus::Json;
using actio::sprint::Breaker;

// `meanwhile` runs while the breaker check is on the wire.
void answerBreaker(SprintFixture& f, int status, std::function<void()> meanwhile = {}) {
    f.services->fetch = [&f, status, meanwhile](const std::string&, const portus::FetchRequest&) {
        require(f.pool->open == 0, "lease held during outbound HTTP");
        if (meanwhile) meanwhile();
        portus::FetchResponse response;
        response.status = status;
        return response;
    };
}

int claimStatus(SprintFixture& f, Breaker& verdict) {
    auto call = f.call();
    try {
        const auto claim = actio::sprint::claimTask(call, "team", "dots", Json(1), "task", {});
        verdict = claim.verdict;
        require(claim.id.empty() == (verdict != Breaker::Allowed), "claim ID does not follow the verdict");
        return 200;
    } catch (const actio::sprint::PlanError& error) {
        return error.status;
    }
}

void checkClaims() {
    auto verdict = Breaker::Unavailable;
    {
        SprintFixture f;
        answerBreaker(f, 200);
        require(claimStatus(f, verdict) == 200 && verdict == Breaker::Allowed && f.pool->written("UPDATE autonomous_sprint_runs") == 1
            && f.pool->written("INSERT INTO autonomous_sprint_events") == 1, "claim not recorded");
    }
    for (const auto& [status, warning] : {std::pair{409, "breaker_open"}, {500, "breaker_unavailable"}}) {
        SprintFixture f;
        answerBreaker(f, status);
        require(claimStatus(f, verdict) == 200 && verdict != Breaker::Allowed && f.pool->writes.at(0).values.at(9) == warning
            && f.pool->writes.at(0).values.at(6) == "NULL", "refused claim left no warning");
    }
    const std::vector<std::function<void(SprintFixture&)>> changes{
        [](SprintFixture& f) { f.set("tasks", "title", "T2"); },
        [](SprintFixture& f) { f.set("tasks", "status", "done"); },
        [](SprintFixture& f) { f.set("tasks", "blockedBy", Json::array({"other"})); f.set("tasks", "status", "open"); },
        [](SprintFixture& f) { f.set("autonomous_sprint_runs", "id", "another"); },
        [](SprintFixture& f) { f.set("autonomous_sprint_runs", "revision", 2); },
        [](SprintFixture& f) { f.set("autonomous_sprint_runs", "status", "paused"); },
        [](SprintFixture& f) { f.setPhase("acceptance"); },
        [](SprintFixture& f) { f.set("sprints", "status", "closed"); },
        [](SprintFixture& f) { f.pool->rows["terpsichore_runs"] = {Json::parse(R"({"taskIds":"[\"task\"]"})")}; }};
    for (const auto& change : changes) {
        SprintFixture f;
        answerBreaker(f, 200, [&] { change(f); });
        require(claimStatus(f, verdict) == 409 && f.pool->writes.empty(), "claim survived a change during the check");
    }
    SprintFixture f;
    answerBreaker(f, 200, [&] { f.pool->rows["api_clients"].clear(); });
    require(claimStatus(f, verdict) == 403 && f.pool->writes.empty(), "disabled client kept its claim");
}

void checkCancelled() {
    SprintFixture f;
    f.services->fetch = [](const std::string&, const portus::FetchRequest&) -> portus::FetchResponse { throw portus::FetchCancelled(); };
    auto verdict = Breaker::Allowed;
    bool cancelled = false;
    try { claimStatus(f, verdict); } catch (const portus::FetchCancelled&) { cancelled = true; }
    require(cancelled && f.pool->writes.empty(), "cancelled check was recorded as unavailable");
}

// Take over what the last pass stored, as the database would.
void adoptState(SprintFixture& f) {
    for (const auto& write : f.pool->writes) {
        if (!write.sql.starts_with("UPDATE sprint_gates")) continue;
        f.set("sprint_gates", "revision", Json::parse(write.values.at(0)));
        f.set("sprint_gates", "stateJson", write.values.at(1));
    }
    f.pool->writes.clear();
}

void checkStart() {
    const auto prepare = [](SprintFixture& f) {
        f.setPhase("planning");
        f.set("sprints", "status", "planning");
        answerBreaker(f, 500);
        auto call = f.call();
        actio::sprint::advanceLoop(call, f.pool->rows["autonomous_sprint_runs"].at(0));  // Records the current scope.
        adoptState(f);
    };
    {
        SprintFixture f;
        prepare(f);
        answerBreaker(f, 200);
        auto call = f.call();
        actio::sprint::advanceLoop(call, f.pool->rows["autonomous_sprint_runs"].at(0));
        require(f.pool->written("UPDATE sprints") == 1, "permitted sprint did not start");
    }
    for (const auto& change : std::vector<std::function<void(SprintFixture&)>>{
             [](SprintFixture& f) { f.set("autonomous_sprint_runs", "status", "paused"); },
             [](SprintFixture& f) { f.set("autonomous_sprint_runs", "revision", 2); },
             [](SprintFixture& f) { f.set("tasks", "title", "T2"); }}) {
        SprintFixture f;
        prepare(f);
        const auto candidate = f.pool->rows["autonomous_sprint_runs"].at(0);
        answerBreaker(f, 200, [&] { change(f); });
        auto call = f.call();
        actio::sprint::advanceLoop(call, candidate);
        require(f.pool->written("UPDATE sprints") == 0, "sprint started on an outdated permission");
    }
}

void checkRules() {
    using namespace actio;
    for (const auto* status : {"running", "paused"})
        for (const auto* effect : {"observe", "start_sprint", "start_next_sprint", "claim_task"})
            for (const auto breaker : {std::optional<Breaker>(), std::optional(Breaker::Allowed), std::optional(Breaker::Open),
                                       std::optional(Breaker::Unavailable)}) {
                const bool result = sprint::canAdvanceLoop(status, effect, breaker);
                require(contracts::advance_loop.post(result, status, effect, breaker), "loop rule differs");
            }
    for (const auto& client : {std::optional<std::string>(), std::optional<std::string>(""), std::optional<std::string>("dots")})
        for (const auto* bound : {"", "dots", "other"})
            require(contracts::loop_owner.post(sprint::ownsLoop(client, bound), client, bound), "loop owner differs");
}
}

int main() {
    try {
        checkClaims();
        checkCancelled();
        checkStart();
        checkRules();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "autonomous: %s\n", error.what());
        return 1;
    }
}
