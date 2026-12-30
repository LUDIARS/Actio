// Domain: planning-support
// A batch over the service link: one delegation whatever is lost or restarted, and a row that ends when Concordia says so.
#include <cstdio>
#include <future>
#include "../delegation/follower.hpp"
#include "../delegation/prompt.hpp"
#include "../input/js_text.hpp"
#include "fake_delegations.hpp"

namespace {
using namespace actio::plansupport;
using fakes::require;
using portus::Json;
using Kind = actio::DelegationError::Kind;
using Watch = DelegationFollower::Watch;

using Rows = std::vector<std::vector<std::optional<std::string>>>;

// terpsichore_runs, as far as the follower's statements go. A long list is read page by page.
struct Table {
    Rows cursor;
    std::size_t page = 0;
    std::map<std::string, Json> rows;
    std::shared_ptr<fakes::Pool> pool = std::make_shared<fakes::Pool>();
    std::shared_ptr<actio::Services> services = actio::makeServices(true, pool);
    std::shared_ptr<fakes::Delegations> desk = std::make_shared<fakes::Delegations>();

    Table() {
        services->delegations = desk;
        desk->pool = pool;
        pool->rules = {
            {"DECLARE actio_rows", [this](const auto&) { cursor = open(); return Rows{}; }, {}},
            {"FETCH FORWARD", [this](const auto&) {
                Rows next;
                for (; next.size() < page && !cursor.empty(); cursor.erase(cursor.begin())) next.push_back(cursor.front());
                return next;
            }, {}},
            {"starts_with(run_id, 'delegation:')", [this](const fakes::Statement& sql) {
                page = std::stoul(sql.sql.substr(sql.sql.rfind(' ')));
                auto first = open();
                if (first.size() > page) first.resize(page);
                return first;
            }, {}},
            {"UPDATE terpsichore_runs", [this](const fakes::Statement& sql) {
                auto& row = rows.at(sql.params.at(2).value());
                row.set("runId", sql.params.at(0) ? Json(*sql.params.at(0)) : Json());
                row.set("state", sql.params.at(1).value());
                return Rows{};
            }, {}},
        };
    }
    Rows open() const {
        Rows found;
        for (const auto& [id, row] : rows)
            if (row.at("state") != Json("completed") && row.at("state") != Json("failed")
                && row.at("runId").as_string().starts_with("delegation:")) found.push_back({row.dump()});
        return found;
    }
    Delegated reserve(const std::string& id, const char* run = "delegation:") {
        rows.emplace(id, Json::object({{"id", id}, {"teamId", "team"}, {"projectId", "At"}, {"actorId", "leader"}, {"state", "submitting"},
                                       {"runId", run}, {"taskIds", R"(["a","b"])"}}));
        return {id, "team", "At", "leader", "submitting", "", 2};
    }
    std::string row(const std::string& id) const { return rows.at(id).at("state").as_string() + ' ' + rows.at(id).at("runId").as_string(); }
    actio::Call call() { return {*services, {}, std::chrono::steady_clock::now() + std::chrono::seconds(5)}; }
    // Runs what was deferred so far.
    void settle() const {
        std::promise<void> done;
        services->defer("done", std::chrono::seconds(5), [&](actio::Call&) { done.set_value(); });
        done.get_future().wait();
    }
};

void checkSubmit() {
    Table table;
    const auto follower = std::make_shared<DelegationFollower>();
    auto call = table.call();
    require(follower->submit(call, table.reserve("e")) == "d1" && table.row("e") == "running delegation:d1", "the batch was not stored");
    const auto& request = table.desk->asked.at("terpsichore:e");
    require(request.at("project") == Json("At") && request.at("reference") == Json("e") && request.at("title") == Json("At のバックログ 2 件の実装")
        && request.at("body") == Json(executionPrompt("team", "At", "e", "leader")), "the request differs");
    require(sliceUtf16(request.at("body").as_string(), 7000) == request.at("body").as_string(), "the request is too long");
    require(follower->progress("e")->state == "awaiting-approval" && !follower->progress("other"), "the progress differs");
    require(table.desk->watches.size() == 1 && table.desk->watches.front().id == "d1", "nobody watches the batch");
}

void checkFirstAnswer() {
    for (const auto& [kind, state] : {std::pair{Kind::Refused, "failed"}, std::pair{Kind::Unsettled, "unknown"}}) {
        Table table;
        table.desk->fails = kind;
        auto call = table.call();
        try {
            std::make_shared<DelegationFollower>()->submit(call, table.reserve("e"));
            throw std::runtime_error("the error was swallowed");
        } catch (const actio::DelegationError& error) {
            require(error.kind == kind, "another error came out");
        }
        require(table.row("e") == std::string(state) + " delegation:", "the row differs after an error");
    }
}

void checkLostAnswer() {
    Table table;
    auto call = table.call();
    table.reserve("e");
    table.reserve("old", "a-run-over-http");
    const auto follower = std::make_shared<DelegationFollower>();
    table.desk->loses = true;
    follower->follow(call, Watch::Renew);
    require(table.row("e") == "submitting delegation:" && follower->progress("e")->reason == "答えがありません", "a lost answer was settled");
    // Not even a refusal proves that the first send never arrived.
    table.desk->fails = Kind::Refused;
    follower->follow(call, Watch::Renew);
    require(table.row("e") == "submitting delegation:", "a batch that may be running was given up");
    table.desk->fails.reset();
    table.desk->loses = false;
    follower->follow(call, Watch::Renew);
    require(table.row("e") == "running delegation:d1" && table.desk->held.size() == 1, "the batch was handed over twice");
    std::printf("lost answer replay: %s held=%zu\n", table.row("e").c_str(), table.desk->held.size());
    require(table.row("old") == "submitting a-run-over-http", "a batch sent over HTTP was touched");
}

void checkEnds() {
    for (const auto& [state, final, row] : {std::tuple{"queued", false, "running"}, std::tuple{"unknown", false, "unknown"},
            std::tuple{"some-later-state", false, "running"}, std::tuple{"done", true, "completed"}, std::tuple{"failed", true, "failed"},
            std::tuple{"needs-human", true, "failed"}, std::tuple{"dismissed", true, "failed"}, std::tuple{"withdrawn", true, "failed"}}) {
        Table table;
        auto call = table.call();
        const auto follower = std::make_shared<DelegationFollower>();
        follower->submit(call, table.reserve("e"));
        call.releaseDb();
        table.desk->move("e", state, final, "理由");
        table.desk->watches.front().moved();
        table.settle();
        require(table.row("e") == std::string(row) + " delegation:d1", std::string("the row differs for ") + state);
        std::printf("fixture state=%s final=%d row=%s\n", state, int(final), table.row("e").c_str());
        require(follower->progress("e")->state == state && follower->progress("e")->reason == "理由", "the progress was not kept");
    }
}

void checkRestart() {
    Table table;
    {
        auto call = table.call();
        std::make_shared<DelegationFollower>()->submit(call, table.reserve("e"));
    }
    // The old process is gone; its watch reaches nobody.
    table.desk->move("e", "running", false);
    table.desk->watches.front().ended();
    table.settle();
    require(table.desk->reads == 0, "a watch of the last process is still heard");
    auto call = table.call();
    const auto follower = std::make_shared<DelegationFollower>();
    follower->follow(call, Watch::Renew);
    require(table.desk->watches.size() == 2 && follower->progress("e")->state == "running", "the batch is not followed after a restart");
    follower->follow(call, Watch::Renew);
    call.releaseDb();
    require(table.desk->watches.size() == 2, "one batch is watched twice");
    // The watch reached its limit of a day while the delegation goes on.
    table.desk->watches.back().ended();
    table.settle();
    require(table.desk->watches.size() == 2, "an ended watch starts again without a pause");
    follower->follow(call, Watch::Renew);
    require(table.desk->watches.size() == 3 && table.row("e") == "running delegation:d1", "nobody watches the batch any more");
    call.releaseDb();
    table.desk->move("e", "done", true);
    table.desk->watches.back().ended();
    table.settle();
    std::printf("restart and watch renewal: %s\n", table.row("e").c_str());
    require(table.row("e") == "completed delegation:d1", "the end was missed");
}

void checkMany() {
    Table table;
    for (int n = 0; n < 60; ++n) table.reserve("e" + std::to_string(n));
    auto call = table.call();
    const auto follower = std::make_shared<DelegationFollower>();
    follower->follow(call, Watch::Keep);
    require(table.desk->held.size() == 60 && table.desk->watches.empty() && table.desk->reads == 0, "a new batch was read or watched");
    table.desk->held.erase("terpsichore:e7");
    follower->follow(call, Watch::Renew);
    require(table.desk->reads == 2 && table.desk->watches.size() == 59 && table.row("e7").starts_with("running "), "a missing delegation was settled");
}

void checkWithoutLink() {
    Table table;
    table.services->delegations = nullptr;
    table.reserve("e");
    auto call = table.call();
    std::make_shared<DelegationFollower>()->follow(call, Watch::Renew);
    require(table.pool->log.empty(), "the database was asked although nobody can be");
}
}

int main() {
    return fakes::run("submit", checkSubmit) | fakes::run("first answer", checkFirstAnswer) | fakes::run("lost answer", checkLostAnswer)
        | fakes::run("ends", checkEnds) | fakes::run("restart", checkRestart) | fakes::run("many", checkMany)
        | fakes::run("without link", checkWithoutLink);
}
