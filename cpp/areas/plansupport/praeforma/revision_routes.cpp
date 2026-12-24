// Domain: planning-support
#include "../input/js_text.hpp"
#include "../input/read.hpp"
#include "portus/util.hpp"
#include "backlog.hpp"
#include "client.hpp"
#include "revision_task.hpp"
#include "routes.hpp"

namespace actio::plansupport {
namespace {
using portus::Json;

const shape::Type& registerShape() {
    using namespace shape;
    static const auto type = object({{"assigneeId", text().min(1)}, {"deadline", instant()},
        {"estimatedMinutes", number().integer().positive()}, {"note", text().trim().min(1).max(5000)}}, Extra::Reject);
    return type;
}

// z.coerce.number() reads the query text the way JavaScript's Number() does.
Json listQuery(const portus::RequestContext& request) {
    using namespace shape;
    static const auto type = object({{"status", oneOf(revisionTaskStatuses()).withDefault("open")},
        {"offset", number().integer().atLeast(0).atMost(10000).withDefault(0)}});
    auto query = Json::object();
    if (const auto status = request.query_first("status")) query.set("status", *status);
    if (const auto offset = request.query_first("offset")) {
        const auto value = jsNumber(*offset);
        if (!value) throw HttpReject(400, "Invalid input: expected number, received NaN");
        query.set("offset", *value);
    }
    return readInput(type, std::move(query));
}

RevisionTarget targetOf(const HttpCall& call) { return {call.param("teamId"), call.param("pid"), call.param("tid")}; }

portus::Reply listTasks(HttpCall& call) {
    const auto query = listQuery(call.request);
    const auto project = call.param("pid");
    call.releaseDb();
    Json page;
    try {
        page = PraeformaClient(call.services).revisionTasks(project, query.at("status").as_string(),
            static_cast<int>(query.at("offset").as_number()));
    } catch (const PraeformaMissing& missing) {
        throw HttpReject(404, missing.what());
    } catch (const std::exception&) {
        throw HttpReject(502, "Pf の仕様修正タスク一覧を取得できません");
    }
    std::vector<std::string> ids;
    for (const auto& task : page.at("items").items()) ids.push_back(task.at("id").as_string());
    page.set("registered", registeredRevisionTasks(Sql(call.db(), call.deadline), call.param("teamId"), project, std::move(ids)));
    return privateJson(page);
}

portus::Reply showTask(HttpCall& call) {
    const auto target = targetOf(call);
    call.releaseDb();
    Json detail;
    try {
        detail = PraeformaClient(call.services).revisionTask(target.project, target.task);
    } catch (const PraeformaMissing& missing) {
        throw HttpReject(404, missing.what());
    } catch (const std::exception&) {
        throw HttpReject(502, "Pf の仕様修正タスクを取得できません");
    }
    const auto registered = registeredRevisionTasks(Sql(call.db(), call.deadline), target.team, target.project, {target.task});
    auto annotations = Json::array(), images = Json::array();
    // Every annotation, known kind or not, as the line the backlog task will carry.
    for (const auto& annotation : detail.at("payload").at("annotations").items())
        annotations.push_back(Json::object({{"id", annotation.at("id")}, {"shotId", annotation.at("shotId")},
            {"kind", annotation.at("kind")}, {"line", revisionAnnotationLine(annotation, annotations.items().size())}}));
    for (const auto& shot : revisionShots(detail))
        images.push_back(Json::object({{"shotId", shot}, {"path", revisionImagePath(target, shot)}}));
    return privateJson(Json::object({{"task", detail.at("task")}, {"scene", revisionSceneName(detail)},
        {"annotations", annotations}, {"images", images},
        {"existingTask", registered.items().empty() ? Json() : registered.items().front()}}));
}

portus::Reply showImage(HttpCall& call) {
    const auto target = targetOf(call);
    call.releaseDb();
    try {
        auto image = PraeformaClient(call.services).revisionTaskImage(target.project, target.task, call.param("shotId"));
        return portus::Reply(200, std::move(image.bytes), {{"Content-Type", image.contentType},
            {"X-Content-Type-Options", "nosniff"}, {"Content-Security-Policy", "default-src 'none'; sandbox"},
            {"Cache-Control", "no-store"}});
    } catch (const PraeformaMissing& missing) {
        throw HttpReject(404, missing.what());
    } catch (const std::exception&) {
        throw HttpReject(502, "Pf の画像を取得できません");
    }
}

portus::Reply registerTask(HttpCall& call) {
    const auto input = readInput(registerShape(), call.bodyOrNull());
    const auto target = targetOf(call);
    // Outside the try block, as in Node: a missing PRAEFORMA_URL is this server's failure (500), not Pf's (502).
    const PraeformaClient pf(call.services, std::chrono::seconds(16));
    call.releaseDb();
    Json detail;
    // Read again right before registering; the revision read here is the one written back.
    try {
        detail = pf.revisionTask(target.project, target.task);
    } catch (const PraeformaMissing& missing) {
        throw HttpReject(404, missing.what());
    } catch (const std::exception&) {
        throw HttpReject(502, "登録前の Pf 仕様修正タスクの再確認に失敗しました");
    }
    const auto& task = detail.at("task");
    if (const auto refusal = admitRevisionRegistration(task)) throw HttpReject(409, *refusal);
    const auto count = detail.at("payload").at("annotations").items().size();
    const auto registration = registerRevisionTask(Sql(call.db(), call.deadline), target.team, target.project, target.task,
        {call.principal.id, call.principal.localOwner()},
        {task.at("title").as_string(),
            "Pf 仕様修正タスク: " + revisionSceneName(detail) + " への指摘 " + std::to_string(count) + " 件",
            revisionTaskRequirements(detail, input.at("note").as_string(), target)}, input, portus::now_ms());
    call.releaseDb();
    auto writeback = Json::object({{"state", "skipped"}});
    if (const auto patch = planRevisionWriteback(task, registration.id)) {
        // A failed write-back never undoes the registration.
        try {
            pf.updateRevisionTask(target.project, target.task, *patch);
            writeback = Json::object({{"state", "applied"}});
        } catch (const std::exception&) {
            writeback = Json::object({{"state", "failed"},
                {"message", "Pf への反映に失敗しました。Pf の画面で対応中にしてください"}});
        }
    }
    return privateJson(Json::object({{"id", registration.id}, {"created", registration.created}, {"writeback", writeback}}),
        registration.created ? 201 : 200);
}
}

void registerRevisionRoutes(Area& area) {
    const RouteOptions options{.timeout = std::chrono::seconds(10)};
    const std::string tasks = "/api/teams/{teamId}/planning/praeforma/projects/{pid}/revision-tasks";
    area.route("GET", tasks, Guard::teamLeader(), listTasks, options);
    area.route("GET", tasks + "/{tid}", Guard::teamLeader(), showTask, options);
    area.route("GET", tasks + "/{tid}/images/{shotId}", Guard::teamLeader(), showImage, options);
    area.route("POST", tasks + "/{tid}/backlog", Guard::teamLeader(), registerTask,
               {.timeout = std::chrono::seconds(20), .maxBodyBytes = {}});  // Reads Pf, then writes back.
}
}
