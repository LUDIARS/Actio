// Domain: planning-support
#include "revision_task.hpp"
#include <stdexcept>
#include "../input/js_text.hpp"
#include "../input/shape.hpp"
#include "portus/util.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:ad4a13c5 */
#include "../contracts/admit_revision_registration_contract.hpp" /* augur-inject:contract-predicate:bca1d244 */
#include "../contracts/plan_revision_writeback_contract.hpp" /* augur-inject:contract-predicate:0b07f23d */
#include "../contracts/revision_annotation_line_contract.hpp" /* augur-inject:contract-predicate:b3f58303 */
#include "../contracts/parse_revision_task_detail_contract.hpp" /* augur-inject:contract-predicate:605a4d4d */

namespace actio::plansupport {
namespace {
using portus::Json;
using namespace shape;

const Type& taskShape() {
    static const auto type = object({
        {"id", text().min(1).max(128)}, {"projectId", text().min(1).max(128)}, {"title", text().max(4000)},
        {"status", oneOf(revisionTaskStatuses())}, {"layoutId", text().nullable()}, {"sceneName", text().nullable()},
        {"app", object({{"name", text().max(200)}, {"build", text().max(200).optional()},
            {"platform", text().max(64).optional()}, {"engine", text().max(32).optional()}}, Extra::Keep)},
        {"annotationCount", number().integer().atLeast(0)}, {"assignee", text().nullable()},
        {"externalRef", text().nullable()}, {"revision", number().integer().positive()}, {"createdAt", text()},
        {"updatedAt", text()}, {"resolvedAt", text().nullable()}}, Extra::Keep);
    return type;
}

const Type& listShape() {
    static const auto type = [] {
        Fields counts;
        for (const auto& status : revisionTaskStatuses()) counts.emplace_back(status, number().integer().atLeast(0));
        return object({{"items", array(taskShape())}, {"hasMore", boolean()}, {"counts", object(std::move(counts))}});
    }();
    return type;
}

const Type& detailShape() {
    const auto id = [] { return text().min(1).max(64); };
    static const auto type = object({
        {"task", taskShape()},
        {"payload", object({
            {"shots", array(object({{"id", id()},
                {"scene", object({{"layoutId", text().optional()}, {"frameId", text().optional()},
                    {"name", text().max(200).optional()}}, Extra::Keep).optional()},
                {"image", object({{"contentType", text()}}, Extra::Keep).optional()}}, Extra::Keep))},
            // An annotation keeps its kind and note even when Actio does not know the kind.
            {"annotations", array(object({{"id", id()}, {"shotId", id()}, {"kind", id()},
                {"note", text().max(2000).withDefault("")}}, Extra::Keep))}})},
        {"images", array(object({{"shotId", id()}, {"contentType", text()}, {"deletedAt", text().nullable()},
            {"url", text().nullable()}}, Extra::Keep))}});
    return type;
}

const Type& targetShape() {
    static const auto type = object({{"id", text().optional()}, {"path", text().optional()}, {"label", text().optional()}});
    return type;
}

void belongs(const Json& task, const std::string& project) {
    if (task.at("projectId") != Json(project)) throw std::runtime_error("Pf 仕様修正タスクの所属が一致しません");
}

std::string targetName(const Json& target) {
    const auto label = oneLine(target.at("label").as_string());
    auto where = oneLine(target.at("path").as_string());
    if (where.empty()) where = oneLine(target.at("id").as_string());
    return !label.empty() && !where.empty() ? label + " (" + where + ")" : label.empty() ? where : label;
}

std::string tuple(const Json& values) {
    std::string joined;
    for (const auto& value : values.items()) joined += (joined.empty() ? "" : ", ") + value.dump();
    return "(" + joined + ")";
}

std::string annotationHead(const Json& annotation) {
    const auto& kind = annotation.at("kind").as_string();
    if (kind == "pen") return "[赤ペン]";
    if (kind == "select") {
        static const auto select = object({{"target", targetShape().optional()}});
        const auto parsed = tryParse(select, annotation);
        const auto name = parsed ? targetName(parsed->at("target")) : std::string();
        return name.empty() ? "[選択]" : "[選択: " + name + "]";
    }
    if (kind == "layout") {
        static const auto layout = object({{"target", targetShape()}, {"rect", numbers(4)}, {"toRect", numbers(4)},
            {"host", object({{"unit", text().max(32).optional()}, {"from", numbers(4)}, {"to", numbers(4)}}).optional()}});
        if (const auto parsed = tryParse(layout, annotation)) {
            // The app's own unit is what the implementer edits; normalized values are the fallback.
            const auto* host = parsed->find("host");
            const auto name = targetName(parsed->at("target"));
            return "[配置: " + (name.empty() ? "対象不明" : name) + "] " + tuple(host ? host->at("from") : parsed->at("rect"))
                + " → " + tuple(host ? host->at("to") : parsed->at("toRect"));
        }
    }
    return "[" + oneLine(kind) + "]";
}
}

const std::vector<std::string>& revisionTaskStatuses() {
    static const std::vector<std::string> statuses{"open", "in_progress", "resolved", "rejected"};
    return statuses;
}

Json parseRevisionTaskList(const Json& raw, const std::string& project) {
    auto list = parse(listShape(), raw);
    for (const auto& task : list.at("items").items()) belongs(task, project);
    return list;
}

Json parseRevisionTaskDetail(const Json& raw, const std::string& project, const std::string& task) { return ::augur::invoke_observed(::augur::ContractSpec{"C-214", "922ecec6", "areas/plansupport/praeforma/revision_task.cpp:108"}, actio::contracts::parse_revision_task_detail, [&]() -> Json { /* augur-inject:contract-wrap:922ecec6 */
    auto detail = parse(detailShape(), raw);
    belongs(detail.at("task"), project);
    if (detail.at("task").at("id") != Json(task)) throw std::runtime_error("Pf 仕様修正タスクが一致しません");
    return detail;
}, raw, project, task); /* augur-inject:contract-end:922ecec6 */ }

void checkRevisionTaskUpdate(const Json& raw, const std::string& project, const std::string& task) {
    static const auto update = object({{"task", taskShape()}});
    const auto parsed = parse(update, raw);
    belongs(parsed.at("task"), project);
    if (parsed.at("task").at("id") != Json(task)) throw std::runtime_error("Pf 仕様修正タスクが一致しません");
}

std::string revisionAnnotationLine(const Json& annotation, std::size_t index) { return ::augur::invoke_observed(::augur::ContractSpec{"C-213", "37669b67", "areas/plansupport/praeforma/revision_task.cpp:122"}, actio::contracts::revision_annotation_line, [&]() -> std::string { /* augur-inject:contract-wrap:37669b67 */
    const auto note = clipCodePoints(oneLine(annotation.at("note").as_string()), 300);
    auto body = annotationHead(annotation);
    if (!note.empty()) body += ' ' + note;
    return std::to_string(index + 1) + ". " + body;
}, annotation, index); /* augur-inject:contract-end:37669b67 */ }

std::string revisionSceneName(const Json& detail) {
    const auto& shots = detail.at("payload").at("shots").items();
    auto name = shots.empty() ? std::string() : oneLine(shots.front().at("scene").at("name").as_string());
    if (name.empty()) name = oneLine(detail.at("task").at("sceneName").as_string());
    if (name.empty()) name = oneLine(detail.at("task").at("app").at("name").as_string());
    return name;
}

std::string revisionImagePath(const RevisionTarget& target, const std::string& shot) {
    const auto part = [](const std::string& value) { return portus::percent_encode_component(value); };
    return "/api/teams/" + part(target.team) + "/planning/praeforma/projects/" + part(target.project)
        + "/revision-tasks/" + part(target.task) + "/images/" + part(shot);
}

std::vector<std::string> revisionShots(const Json& detail) {
    std::vector<std::string> shots;
    for (const auto& image : detail.at("images").items())
        if (!image.at("url").is_null() && image.at("deletedAt").is_null()) shots.push_back(image.at("shotId").as_string());
    return shots;
}

std::string revisionTaskRequirements(const Json& detail, const std::string& note, const RevisionTarget& target) {
    const auto& task = detail.at("task");
    const auto& build = task.at("app").at("build").as_string();
    auto lines = "Pf 仕様修正タスク " + task.at("projectId").as_string() + '/' + task.at("id").as_string()
        + " (revision " + task.at("revision").dump() + ")\nシーン: " + revisionSceneName(detail) + " ("
        + oneLine(task.at("app").at("name").as_string()) + (build.empty() ? "" : ' ' + build) + ")\n精査: " + note + "\n指摘:";
    const auto& annotations = detail.at("payload").at("annotations").items();
    for (std::size_t index = 0; index < annotations.size(); ++index)
        lines += '\n' + revisionAnnotationLine(annotations[index], index);
    for (const auto& shot : revisionShots(detail)) lines += "\n画像 " + shot + ": " + revisionImagePath(target, shot);
    return lines;
}

std::optional<std::string> admitRevisionRegistration(const Json& task) { return ::augur::invoke_observed(::augur::ContractSpec{"C-211", "a982a641", "areas/plansupport/praeforma/revision_task.cpp:163"}, actio::contracts::admit_revision_registration, [&]() -> std::optional<std::string> { /* augur-inject:contract-wrap:a982a641 */
    if (task.at("status") == Json("resolved")) return "Pf で対応済みの仕様修正タスクは登録できません";
    if (task.at("status") == Json("rejected")) return "Pf で却下された仕様修正タスクは登録できません";
    return std::nullopt;
}, task); /* augur-inject:contract-end:a982a641 */ }

std::optional<Json> planRevisionWriteback(const Json& task, const std::string& actioTask) { return ::augur::invoke_observed(::augur::ContractSpec{"C-212", "c8b9c327", "areas/plansupport/praeforma/revision_task.cpp:169"}, actio::contracts::plan_revision_writeback, [&]() -> std::optional<Json> { /* augur-inject:contract-wrap:c8b9c327 */
    const Json reference = "actio:" + actioTask;
    if (task.at("status") == Json("open"))
        return Json::object({{"expectedRevision", task.at("revision")}, {"status", "in_progress"}, {"externalRef", reference}});
    // Another process already took it: add the reference and leave its assignee alone.
    if (task.at("status") == Json("in_progress") && task.at("externalRef") != reference)
        return Json::object({{"expectedRevision", task.at("revision")}, {"externalRef", reference}});
    return std::nullopt;
}, task, actioTask); /* augur-inject:contract-end:c8b9c327 */ }
}
