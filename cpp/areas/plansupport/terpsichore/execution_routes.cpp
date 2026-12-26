// Domain: planning-support
#include <algorithm>
#include "../delegation/follower.hpp"
#include "../delegation/prompt.hpp"
#include "actio/team/ledger.hpp"
#include "engine.hpp"
#include "ledger_event.hpp"
#include "portus/util.hpp"
#include "routes.hpp"
#include "store.hpp"
#include "write_input.hpp"

namespace actio::plansupport {
namespace {
using portus::Json;
using engine::ConcordiaExecutionClient;

constexpr const char* contractMismatch = "委託の入力またはCc応答が契約と一致しません";

ConcordiaExecutionClient concordiaOf(const Services& services) { return {services.setting("CONCORDIA_URL"), services.fetch}; }

// These routes answer every contract mismatch, of the request or of Concordia, with one message.
HttpHandler inContract(HttpHandler handler) {
    return [handler = std::move(handler)](HttpCall& call) {
        try {
            return handler(call);
        } catch (const shape::Mismatch&) {
            throw HttpReject(400, contractMismatch);
        } catch (const engine::ShapeError&) {
            throw HttpReject(400, contractMismatch);
        } catch (const engine::ServiceError& refused) {
            throw HttpReject(refused.status, refused.what());
        }
    };
}

std::string executionState(const std::string& status) {
    if (status == "completed") return "completed";
    return status == "failed" || status == "spawn_failed" || status == "cancelled" ? "failed" : "running";
}

// The mark of a delegation is for the row alone; everybody else sees the id Concordia gave.
Json shown(Json execution) {
    if (const auto delegation = delegationIn(execution.at("runId"))) execution.set("runId", delegation->empty() ? Json() : Json(*delegation));
    return execution;
}

std::string queriedProject(const HttpCall& call) {
    static const auto type = shape::text().min(1).max(120);
    const auto project = call.request.query_first("projectId");
    return shape::parse(type, project ? std::optional<Json>(*project) : std::nullopt).as_string();
}

// The saved plan of a whole project, its current assessment and the tasks a batch would take.
struct Source { Json saved, report, selected; };
Source readSource(HttpCall& call, const std::string& project) {
    const auto team = call.param("teamId");
    const Sql sql(call.db(), call.deadline);
    auto saved = loadGuidance(sql, team, project, nullptr);
    if (saved.is_null()) throw HttpReject(409, "対象プロジェクトの全スプリント支援計画を先に保存してください");
    const auto plan = readTeamPlan(call.db(), call.deadline, team);
    const auto autonomous = autonomousSprint(sql, team);
    auto report = assessTeam(saved.at("input"), plan.tasks, plan.sprints);
    auto eligible = Json::array();
    // The autonomous loop controls its own sprint; only its finished tasks still count as prerequisites.
    for (const auto& task : plan.tasks.items())
        if (autonomous.as_string().empty() || task.at("sprintId") != autonomous || task.at("status") == Json("done")) eligible.push_back(task);
    auto selected = engine::executionCandidates(eligible, report);
    return {std::move(saved), std::move(report), std::move(selected)};
}

Json manifestOf(const Source& source) {
    return engine::buildExecutionManifest(source.saved.at("input"), source.saved.at("revision"), source.selected, source.report);
}

portus::Reply templates(HttpCall& call) {
    call.releaseDb();
    // The owner picks the worker when approving the delegation in Concordia.
    if (call.services.delegations) return privateJson(Json::object({{"templates", Json::array()}, {"chosenOnApproval", true}}));
    return privateJson(Json::object({{"templates", concordiaOf(call.services).listTemplates()}}));
}

portus::Reply preview(HttpCall& call) {
    const auto source = readSource(call, queriedProject(call));
    auto tasks = Json::array();
    for (const auto& task : source.selected.items()) tasks.push_back(Json::object({{"id", task.at("id")}, {"title", task.at("title")}}));
    return privateJson(Json::object({{"planRevision", source.saved.at("revision")},
        {"sourceFingerprint", source.report.at("sourceFingerprint")}, {"tasks", tasks}}));
}

portus::Reply manifest(HttpCall& call) {
    return privateJson(executionManifest(Sql(call.db(), call.deadline), call.param("teamId"), call.param("id")));
}

// Asks once within the request. Whatever stays open is the follower's.
portus::Reply delegate(HttpCall& call, DelegationFollower& follower, const std::string& team, const Source& source) {
    const auto record = reserveExecution(Sql(call.db(), call.deadline), team, call.principal.id, manifestOf(source), portus::now_ms(),
                                         std::string(delegationMark));
    auto execution = shown(record);
    const auto ledger = [&](const std::optional<std::string>& run) {
        team::recordLedgerEvent(call.services, sprintDecisionEvent(record, "Concordia", source.selected, run.has_value(), run));
    };
    try {
        const auto id = follower.submit(call, {.execution = record.at("id").as_string(), .team = team,
            .project = record.at("projectId").as_string(), .actor = call.principal.id, .state = "submitting", .id = {},
            .tasks = record.at("taskIds").items().size()});
        ledger(id);
        execution.set("runId", id);
        execution.set("state", "running");
        return privateJson(Json::object({{"execution", execution}}), 202);
    } catch (const DelegationError& error) {
        if (error.kind == DelegationError::Kind::Refused) throw HttpReject(409, error.what());
        ledger(std::nullopt);
        execution.set("state", "unknown");
        return privateJson(Json::object({{"error", std::string(error.what()) + "。つながり次第、同じ委託を自動で確かめます"},
                                         {"execution", execution}}), 502);
    }
}

portus::Reply start(HttpCall& call, DelegationFollower& follower) {
    const auto input = engine::parseExecutionStart(call.bodyOrNull());
    const auto team = call.param("teamId");
    const auto& project = input.at("projectId").as_string();
    const auto& callName = input.at("callName").as_string();
    const auto source = readSource(call, project);
    if (source.saved.at("revision") != input.at("planRevision"))
        throw HttpReject(409, "支援計画が更新されています。保存済み計画を読み直してください");
    if (source.report.at("sourceFingerprint") != input.at("sourceFingerprint"))
        throw HttpReject(409, "タスクかスプリントが変更されています。再評価してください");
    if (source.selected.items().empty()) throw HttpReject(409, "定義と依存が揃った未着手のAIタスクがありません");
    if (call.services.delegations) return delegate(call, follower, team, source);
    call.releaseDb();
    const auto concordia = concordiaOf(call.services);
    const auto target = concordia.resolve(project, callName);

    const auto accepted = manifestOf(source);
    auto record = reserveExecution(Sql(call.db(), call.deadline), team, call.principal.id, accepted, portus::now_ms(), std::nullopt);
    call.releaseDb();
    const auto id = record.at("id").as_string();
    const auto observe = [&](const std::optional<std::string>& run, const std::string& state) {
        observeExecution(Sql(call.db(), call.deadline), id, run, state);
        team::recordLedgerEvent(call.services, sprintDecisionEvent(record, callName, source.selected, run.has_value(), run));
        record.set("state", state);
    };
    try {
        const auto run = concordia.invoke(callName, target, executionPrompt(team, project, id, call.principal.id), "terpsichore:" + id);
        observe(run.id, executionState(run.status));
        record.set("runId", run.id);
        return privateJson(Json::object({{"execution", record}}), 202);
    } catch (const std::exception&) {
        // Concordia may have accepted the batch even when its answer was lost. Never send it again here.
        observe(std::nullopt, "unknown");
        return privateJson(Json::object({{"error", "Ccの受付結果が未確定です。再送せず実行状態を確認してください"}, {"execution", record}}), 502);
    }
}

portus::Reply status(HttpCall& call, DelegationFollower& follower) {
    const auto project = queriedProject(call);
    const auto team = call.param("teamId");
    auto execution = latestExecution(Sql(call.db(), call.deadline), team, project);
    if (execution.is_null())
        return privateJson(Json::object({{"execution", nullptr}, {"remainingTaskIds", Json::array()}, {"remoteStatus", nullptr}}));
    Json remoteStatus;
    std::optional<std::string> remoteReason;
    const auto state = execution.at("state").as_string();
    const bool open = state == "submitting" || state == "running" || state == "unknown";
    if (delegationIn(execution.at("runId"))) {
        // Only the database and what the follower has heard, so the answer never waits for Concordia.
        const auto heard = follower.progress(execution.at("id").as_string()).value_or(DelegationFollower::Progress{});
        if (open && heard.state.empty()) follower.wake(call.services, DelegationFollower::Watch::Renew);
        if (!heard.state.empty()) remoteStatus = heard.state;
        remoteReason = heard.reason;
        execution = shown(std::move(execution));
    } else if (open) {
        call.releaseDb();
        const auto concordia = concordiaOf(call.services);
        const auto id = execution.at("id").as_string();
        auto runId = execution.at("runId").as_string();
        if (runId.empty())
            if (const auto recovered = concordia.recover("terpsichore:" + id)) runId = recovered->id;
        const auto run = runId.empty() ? std::nullopt : concordia.followContinuations(runId);
        remoteStatus = run ? run->status : "unknown";
        const auto next = run ? executionState(run->status) : "unknown";
        const Json known = run ? Json(run->id) : execution.at("runId");
        observeExecution(Sql(call.db(), call.deadline), id,
            known.is_null() ? std::nullopt : std::optional(known.as_string()), next);
        execution.set("runId", known);
        execution.set("state", next);
    }
    const auto plan = readTeamPlan(call.db(), call.deadline, team);
    auto remaining = Json::array();
    for (const auto& id : execution.at("taskIds").items())
        if (std::ranges::none_of(plan.tasks.items(), [&](const Json& task) { return task.at("id") == id && task.at("status") == Json("done"); }))
            remaining.push_back(id);
    auto answer = Json::object({{"execution", execution}, {"remoteStatus", remoteStatus}, {"remainingTaskIds", remaining}});
    if (remoteReason) answer.set("remoteReason", *remoteReason);
    return privateJson(answer);
}
}

void registerExecutionRoutes(Area& area, const std::shared_ptr<DelegationFollower>& follower) {
    // Up to three answers of 15 seconds from Concordia, with database work before and after them.
    const RouteOptions options{.timeout = std::chrono::seconds(60), .maxBodyBytes = supportBodyLimit};
    const std::string base = "/api/teams/{teamId}/planning/terpsichore/execution";
    area.route("GET", base + "/templates", Guard::teamLeader(), inContract(templates), options);
    area.route("GET", base + "/preview", Guard::teamLeader(), inContract(preview), options);
    area.route("GET", base + "/{id}/manifest", Guard::teamMember(), inContract(manifest), options);
    area.route("POST", base, Guard::teamLeader(), inContract([follower](HttpCall& call) { return start(call, *follower); }), options);
    area.route("GET", base, Guard::teamMember(), inContract([follower](HttpCall& call) { return status(call, *follower); }), options);
}
}
