// Domain: sprint-human-gates
// One judgement, stored once: its request hash, repeats, stored refusals and what a late failure leaves behind.
#include <cstdio>
#include <set>
#include "terpsichore/store/phases.hpp"
#include "table_pool.hpp"

namespace {
using portus::Json;
using actio::sprint::Outcome;

struct Decision : SprintFixture {
    Json input = Json::object({{"eventId", "ui:é😀/"}, {"action", "hold"}, {"expectedRevision", 1},
        {"sourceFingerprint", std::string(64, 'a')}, {"reason", "\u2028\"\\\n\x7f\x01"}, {"taskIds", Json::array()}});

    Decision() {
        pool->rows["autonomous_sprint_runs"].clear();
        pool->rows["team_members"] = {Json::parse(R"({"role":"leader"})")};
    }
    Outcome decide(const char* actor = "person") {
        auto current = call();
        return actio::sprint::decidePhaseOnce(current, "team", "sprint", actor, input, true);
    }
    // Let the next judgement start from the current version.
    void observe() {
        auto current = call();
        actio::sprint::viewPhase(current, "team", "sprint");
        for (const auto& write : pool->writes)
            if (write.sql.starts_with("UPDATE sprint_gates")) {
                set("sprint_gates", "revision", Json::parse(write.values.at(0)));
                set("sprint_gates", "stateJson", write.values.at(1));
            }
        pool->writes.clear();
        const auto state = Json::parse(pool->rows["sprint_gates"].at(0).at("stateJson").as_string());
        input.set("expectedRevision", state.at("revision"));
        input.set("sourceFingerprint", state.at("sourceFingerprint"));
    }
};

void checkHash() {
    Decision d;
    require(d.decide().outcome == "rejected" && d.pool->writes.size() == 1, "outdated decision not stored alone");
    // JSON.stringify and sha256 of the same request, computed with Node.
    require(d.pool->writes[0].values.at(3) == "e4fe60a5d6cad6513ec625e81905aff6f6c3d7d750fc4da5aef3d20d687506a2", "request hash differs");
}

void checkRepeats() {
    Decision d;
    const std::string hash = "e4fe60a5d6cad6513ec625e81905aff6f6c3d7d750fc4da5aef3d20d687506a2";
    d.pool->rows["sprint_gate_events"] = {Json::object({{"requestHash", hash}, {"outcome", "applied"}, {"reason", "R"}})};
    const auto repeated = d.decide();
    require(repeated.outcome == "applied" && repeated.reason == "R" && d.pool->writes.empty(), "repeat applied again");
    const auto conflicts = [&](const char* actor) {
        try {
            d.decide(actor);
            return false;
        } catch (const actio::sprint::PlanError& error) {
            return error.status == 409 && d.pool->writes.empty();
        }
    };
    require(conflicts("another"), "another person reused an answer");
    d.input.set("reason", "other");
    require(conflicts("person"), "answer reused for other content");
}

void checkRollback() {
    Decision reference;
    reference.setPhase("planning");
    reference.set("sprints", "status", "planning");
    reference.observe();
    reference.input.set("action", "approve");
    require(reference.decide().outcome == "applied" && reference.pool->written("UPDATE sprints") == 1, "approval not applied");
    std::set<std::string> statements;
    for (const auto& write : reference.pool->writes) statements.insert(write.sql.substr(0, write.sql.find('(')));
    require(statements.size() >= 4, "approval wrote too little");
    for (const auto& statement : statements) {
        Decision d;
        d.setPhase("planning");
        d.set("sprints", "status", "planning");
        d.observe();
        d.input.set("action", "approve");
        d.pool->failOn = statement;
        bool failed = false;
        try { d.decide(); } catch (const std::runtime_error&) { failed = true; }
        require(failed && d.pool->writes.empty(), "partial approval survived a failed write");
    }
}
}

int main() {
    try {
        checkHash();
        checkRepeats();
        checkRollback();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "decide: %s\n", error.what());
        return 1;
    }
}
