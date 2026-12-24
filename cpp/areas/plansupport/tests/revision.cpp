// Domain: planning-support
// Pf revision tasks: the contract with Pf, the lines written into the Actio task, and the write-back.
#include "praeforma/revision_task.hpp"
#include "contracts/admit_revision_registration_contract.hpp"
#include "contracts/parse_revision_task_detail_contract.hpp"
#include "contracts/plan_revision_writeback_contract.hpp"
#include "contracts/praeforma_request_headers_contract.hpp"
#include "contracts/revision_annotation_line_contract.hpp"
#include "fakes.hpp"
#include "praeforma/client.hpp"
#include "praeforma/routes.hpp"
#include "portus/util.hpp"

namespace {
using namespace actio::plansupport;
using fakes::require;
using portus::Json;

Json task(const char* status, Json reference = nullptr) {
    return Json::object({{"id", "T"}, {"projectId", "P"}, {"title", "直す"}, {"status", status}, {"layoutId", nullptr}, {"sceneName", nullptr},
        {"app", Json::object({{"name", "作品"}})}, {"annotationCount", 1}, {"assignee", nullptr}, {"externalRef", std::move(reference)},
        {"revision", 4}, {"createdAt", ""}, {"updatedAt", ""}, {"resolvedAt", nullptr}});
}
Json detail(const char* status) {
    return Json::object({{"task", task(status)}, {"payload", Json::object({{"shots", Json::array()},
        {"annotations", Json::array({Json::object({{"id", "a"}, {"shotId", "s"}, {"kind", "pen"}})})}})}, {"images", Json::array()}});
}

void checkDecisions() {
    for (const char* status : {"open", "in_progress", "resolved", "rejected"}) {
        for (const char* reference : {"", "actio:A"}) {
            const auto row = task(status, *reference ? Json(reference) : Json());
            require(actio::contracts::admit_revision_registration.post(admitRevisionRegistration(row), row), "admission breaks its contract");
            const std::string id = "A";
            require(actio::contracts::plan_revision_writeback.post(planRevisionWriteback(row, id), row, id), "write-back breaks its contract");
        }
    }
    const std::string base = "https://PF.example:8443/x/", token = "t", read = "GET", write = "PATCH";
    require(actio::contracts::praeforma_request_headers.post(praeformaRequestHeaders(base, token, read), base, token, read)
        && actio::contracts::praeforma_request_headers.post(praeformaRequestHeaders(base, token, write), base, token, write), "headers");
    const std::string project = "P", id = "T";
    const auto raw = detail("open");
    require(actio::contracts::parse_revision_task_detail.post(parseRevisionTaskDetail(raw, project, id), raw, project, id), "detail");
    for (const auto& [otherProject, otherTask] : {std::pair("Q", "T"), std::pair("P", "U")}) {
        bool refused = false;
        try { parseRevisionTaskDetail(raw, otherProject, otherTask); } catch (const std::runtime_error&) { refused = true; }
        require(refused, "another task's answer was accepted");
    }
}

void checkLines() {
    const auto line = [](const char* annotation) {
        const auto parsed = Json::parse(annotation);
        const std::size_t index = 1;
        auto text = revisionAnnotationLine(parsed, index);
        require(actio::contracts::revision_annotation_line.post(text, parsed, index), "line breaks its contract");
        return text;
    };
    require(line(R"({"kind":"pen","note":""})") == "2. [赤ペン]", "pen");
    require(line(R"({"kind":"select","note":"a\nb","target":{"label":" L ","path":"","id":"i"}})") == "2. [選択: L (i)] a b", "select");
    require(line(R"({"kind":"layout","note":"","target":{},"rect":[0,0,1,1],"toRect":[0,0.5,1,1]})") == "2. [配置: 対象不明] (0, 0, 1, 1) → (0, 0.5, 1, 1)", "layout");
    require(line(R"({"kind":"layout","note":"n","rect":[0,0,1,1],"toRect":[0,0,1,1]})") == "2. [layout] n", "a layout without a target");
    require(line(R"({"kind":"a\nb","note":"n"})") == "2. [a b] n", "an unknown kind");
}

void checkRegistration() {
    fakes::Harness app([](actio::Area& area) { registerRevisionRoutes(area); });
    app.pool->rules.push_back({"FROM team_refs", [](const fakes::Statement&) { return std::vector<std::vector<std::optional<std::string>>>{{"1"}}; }, {}});
    app.setting = [](const std::string& key) { return key == "PRAEFORMA_URL" ? "http://pf" : ""; };
    int updates = 0;
    app.answer = [&](const std::string&, const portus::FetchRequest& request) {
        if (request.method != "PATCH") return fakes::json(detail("open"));
        ++updates;
        require(app.pool->log.back().sql == "COMMIT", "Pf was updated before the registration was committed");
        return fakes::json(Json::object(), 409);
    };
    const std::string tasks = "/api/teams/team/planning/praeforma/projects/P/revision-tasks/T";
    const auto reply = app.send("POST", tasks + "/backlog",
        R"({"assigneeId":"actio-local","deadline":"2026-12-24T10:00:00Z","estimatedMinutes":1,"note":"n"})");
    const auto body = Json::parse(reply.body);
    require(reply.status == 201 && body.at("created") == Json(true) && body.at("writeback").at("state") == Json("failed") && updates == 1,
        "a refused write-back undid or repeated the registration: " + reply.body);
    require(app.pool->position("actio-planning") == std::string::npos && app.pool->count("pg_advisory_xact_lock") == 2
        && app.pool->position("SELECT id FROM tasks") < app.pool->position("INSERT INTO tasks"), "locks differ");

    app.answer = [](const std::string&, const portus::FetchRequest&) {
        portus::FetchResponse image;
        image.status = 200;
        image.headers.add("content-type", "image/png");
        image.body = std::string("\x89PNG\0x", 6);
        return image;
    };
    const auto image = app.send("GET", tasks + "/images/s");
    const auto header = [&](std::string_view name) {
        for (const auto& [key, value] : image.headers) if (portus::to_lower(key) == name) return value;
        return std::string();
    };
    require(image.status == 200 && image.body.size() == 6 && header("content-type") == "image/png"
        && header("content-security-policy") == "default-src 'none'; sandbox" && header("x-content-type-options") == "nosniff"
        && header("cache-control") == "no-store", "image relay differs");
}
}

int main() {
    return fakes::run("decisions", checkDecisions) | fakes::run("lines", checkLines) | fakes::run("registration", checkRegistration);
}
