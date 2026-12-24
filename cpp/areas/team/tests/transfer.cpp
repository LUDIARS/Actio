// Domain: team-management
// Sprint transfers: input, locks, preview, receipt, reversal and rollback. The refusals run against PostgreSQL in
// cpp/golden/team_planning.json; here the statements and the transaction are checked.
#include "contracts/sprint_transfer_contract.hpp"
#include "sprint_transfer.hpp"
#include "support.hpp"

namespace {
using namespace team_test;
using namespace actio::team;
constexpr auto receipt = R"({"sprintIds":["s1"],"taskIds":["t1","t2"],"groupIds":["g"]})";
const std::string record = "11111111-1111-4111-8111-111111111111";

void checkInput() {
    const auto parse = [](const char* text) { return parseSprintTransfer(Json::parse(text)); };
    const auto full = parse(R"({"fromTeamId":" 　old ","toTeamId":"new","apply":true,"reverseTransferId":"11111111-1111-4111-8111-111111111111"})");
    require(full.transfer && full.transfer->fromTeamId == "old" && full.transfer->apply && full.transfer->reverseTransferId == record, "input differs");
    require(parse(R"({"fromTeamId":"a","toTeamId":"b"})").transfer->apply == false, "a transfer applies by default");
    for (const auto* text : {"null", "[]", "{}", R"({"fromTeamId":"a","toTeamId":" "})", R"({"fromTeamId":"a","toTeamId":"b","x":1})",
            R"({"fromTeamId":"a","toTeamId":"b","apply":1})", R"({"fromTeamId":"a","toTeamId":"b","reverseTransferId":null})",
            R"({"fromTeamId":"a","toTeamId":"b","reverseTransferId":"11111111-1111-9111-8111-111111111111"})",
            R"({"fromTeamId":"a","toTeamId":"b","reverseTransferId":"11111111-1111-4111-7111-111111111111"})", R"({"fromTeamId":"a","toTeamId":"b\u0000"})"})
        require(!parse(text).transfer && !parse(text).issues.items().empty(), "invalid input accepted");
}

struct Database {
    ScriptedPool pool;
    bool reversed = false;
    bool failReceipt = false;
    std::string recorded = receipt;
    Database() {
        pool.answer = [this](const ScriptedPool::Query& query, portus::DbResult& result) {
            const auto& sql = query.sql;
            if (sql.contains("pg_advisory_xact_lock")) result.append({""});
            else if (sql.contains("FROM team_refs")) result.append({*query.params.at(0)});
            else if (sql.contains("moved_ids_json FROM")) result.append({"new", "old", recorded});
            else if (sql.contains("WHERE reverses_id")) { if (reversed) result.append({"1"}); }
            else if (sql.contains("status <> 'closed'")) return;
            else if (sql.contains("FROM sprints")) {
                result.append({"s1", "active", "2027-01-04", "2027-01-10"});
                result.append({"s2", "planning", "2027-01-11", "2027-01-17"});
            } else if (sql.contains("FROM tasks") && query.params.at(1) == "s1") {
                require(sql.ends_with("FOR UPDATE"), "tasks were read without a row lock");
                result.append({"t1", "old"});
                result.append({"t2", "old"});
            } else if (sql.contains("SELECT DISTINCT") && query.params.at(1) == "s1") result.append({"g", "old"});
            else if (sql.contains("INSERT INTO sprint_transfers") && failReceipt) throw portus::DbDisconnected("lost");
        };
    }
    Json run(SprintTransfer input) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        auto connection = pool.acquire(deadline);
        const auto report = transferTeamSprints(*connection, deadline, input, "actio-local");
        require(actio::contracts::sprint_transfer.post(report, *connection, deadline, input, "actio-local"), "transfer contract failed");
        return report;
    }
    std::size_t writes() const { return pool.matching("UPDATE ").size() + pool.matching("INSERT ").size(); }
};

void checkTransfer() {
    Database preview;
    const auto report = preview.run({"old", "new", false, std::nullopt});
    require(report.dump() == R"({"fromTeamId":"old","toTeamId":"new","dryRun":true,"transferId":null,"sprintIds":["s1","s2"],"taskIds":["t1","t2"],"groupIds":["g"]})"
        && preview.writes() == 0, "a preview wrote or reported other ids");
    const auto& queries = preview.pool.queries;
    require(queries[0].params.at(0) == "actio-planning:new" && queries[1].params.at(0) == "actio-planning:old"
        && queries[2].sql == "LOCK TABLE tasks IN SHARE ROW EXCLUSIVE MODE" && queries[3].params.at(0) == "new"
        && queries[3].sql.ends_with("FOR SHARE") && queries[4].params.at(0) == "old", "lock order differs from Node");

    Database applied;
    require(applied.run({"old", "new", true, std::nullopt}).at("transferId").is_string(), "a transfer left no receipt");
    const auto stored = applied.pool.matching("INSERT INTO sprint_transfers").front();
    require(applied.writes() == 8 && stored.params.at(3) == "actio-local" && !stored.params.at(6)
        && stored.params.at(4) == R"({"sprintIds":["s1","s2"],"taskIds":["t1","t2"],"groupIds":["g"]})"
        && applied.pool.transactions == std::vector<std::string>{"begin", "commit"}, "transfer writes differ");

    Database failing;
    failing.failReceipt = true;
    bool lost = false;
    try {
        failing.run({"old", "new", true, std::nullopt});
    } catch (const portus::DbDisconnected&) {
        lost = true;
    }
    require(lost && failing.pool.transactions.back() == "rollback", "a failed receipt kept the move");
}

int refusal(Database& database, const SprintTransfer& input) {
    try {
        database.run(input);
    } catch (const actio::HttpReject& rejected) {
        require(database.pool.transactions.empty() || database.pool.transactions.back() == "rollback", "a refusal committed");
        return rejected.status;
    }
    return 200;
}

void checkReversal() {
    Database database;
    const auto report = database.run({"old", "new", true, record});
    require(report.at("sprintIds").dump() == R"(["s1"])", "a reversal moved a sprint outside the receipt");
    require(database.pool.matching("INSERT INTO sprint_transfers").front().params.at(6) == record, "the reversal is not linked");
    Database changed;
    changed.recorded = R"({"sprintIds":["s1"],"taskIds":["t1"],"groupIds":["g"]})";
    require(refusal(changed, {"old", "new", true, record}) == 409 && changed.writes() == 0, "a changed selection was reversed");
    Database done;
    done.reversed = true;
    require(done.run({"old", "new", true, record}).at("transferId").is_null() && done.writes() == 0, "a transfer was reversed twice");
    Database direction, same;
    require(refusal(direction, {"new", "old", true, record}) == 400 && refusal(same, {"old", "old", true, std::nullopt}) == 400
        && same.pool.queries.empty(), "a wrong direction was accepted");
}
}

int main() { return run({checkInput, checkTransfer, checkReversal}); }
