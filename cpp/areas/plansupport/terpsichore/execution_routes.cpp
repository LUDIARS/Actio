// Domain: external-modules
#include <algorithm>
#include "actio/team/ledger.hpp"
#include "engine.hpp"
#include "ledger_event.hpp"
#include "portus/util.hpp"
#include "prompt.hpp"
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
HttpHandler inContract(portus::Reply (*handler)(HttpCall&)) {
    return [handler](HttpCall& call) {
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

portus::Reply templates(HttpCall& call) {
    call.releaseDb();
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

portus::Reply start(HttpCall& call) {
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
    call.releaseDb();
    const auto concordia = concordiaOf(call.services);
    const auto target = concordia.resolve(project, callName);

    const auto accepted = engine::buildExecutionManifest(source.saved.at("input"), source.saved.at("revision"), source.selected, source.report);
    auto record = reserveExecution(Sql(call.db(), call.deadline), team, call.principal.id, accepted, portus::now_ms());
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

portus::Reply status(HttpCall& call) {
    const auto project = queriedProject(call);
    const auto team = call.param("teamId");
    auto execution = latestExecution(Sql(call.db(), call.deadline), team, project);
    if (execution.is_null())
        return privateJson(Json::object({{"execution", nullptr}, {"remainingTaskIds", Json::array()}, {"remoteStatus", nullptr}}));
    Json remoteStatus;
    const auto& state = execution.at("state").as_string();
    if (state == "submitting" || state == "running" || state == "unknown") {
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
    return privateJson(Json::object({{"execution", execution}, {"remoteStatus", remoteStatus}, {"remainingTaskIds", remaining}}));
}
}

void registerExecutionRoutes(Area& area) {
    // Up to three answers of 15 seconds from Concordia, with database work before and after them.
    const RouteOptions options{.timeout = std::chrono::seconds(60), .maxBodyBytes = supportBodyLimit};
    const std::string base = "/api/teams/{teamId}/planning/terpsichore/execution";
    area.route("GET", base + "/templates", Guard::teamLeader(), inContract(templates), options);
    area.route("GET", base + "/preview", Guard::teamLeader(), inContract(preview), options);
    area.route("GET", base + "/{id}/manifest", Guard::teamMember(), inContract(manifest), options);
    area.route("POST", base, Guard::teamLeader(), inContract(start), options);
    area.route("GET", base, Guard::teamMember(), inContract(status), options);
}
}
