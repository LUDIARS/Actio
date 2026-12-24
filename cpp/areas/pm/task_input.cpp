// Domain: project-management
#include "task_input.hpp"
#include <algorithm>
#include <array>
#include "evidence.hpp"
#include "pm_resource_read.hpp"
#include "pm_tracked_task.hpp"
#include "portus/util.hpp"
#include "project.hpp"
#include "write_input.hpp"

namespace actio::pm {
namespace {
using portus::Json;
constexpr std::array fields{"title", "description", "status", "priority", "assignees", "labels", "dueDate", "estimatedHours", "blockedBy"};

const char* typeName(const Json& value) {
    if (value.is_null()) return "null";
    if (value.is_array()) return "array";
    if (value.is_string()) return "string";
    return value.is_number() ? "number" : "boolean";
}

// One entry per problem, in the order zod lists them: the items first, then the array's own length.
void checkTexts(const std::string& field, const Json& value, std::size_t limit, Json& issues) {
    if (!value.is_array()) {
        issues.push_back(field);
        return;
    }
    for (std::size_t i = 0; i < value.items().size(); ++i)
        if (const auto& item = value.items()[i]; !item.is_string() || utf16Length(item.as_string()) > 200)
            issues.push_back(field + '.' + std::to_string(i));
    if (value.items().size() > limit) issues.push_back(field);
}

void check(const std::string& field, const Json& value, Json& issues) {
    if (field == "assignees" || field == "labels" || field == "blockedBy")
        return checkTexts(field, value, field == "assignees" ? 100 : 200, issues);
    const bool valid = field == "estimatedHours"
        ? value.is_null() || (value.is_number() && value.as_number() >= 0 && value.as_number() <= 10'000)
        : pmTrackedFieldAccepts(field, value);
    if (!valid) issues.push_back(field);
}

Json textsOnly(const Json& list) {
    auto texts = Json::array();
    for (const auto& item : list.items())
        if (item.is_string()) texts.push_back(item);
    return texts;
}
}

TaskInput parseTaskInput(std::string_view text) {
    TaskInput input;
    const auto expectObject = [&](const char* received) {
        input.issues.push_back(std::string("Invalid input: expected object, received ") + received);
        return input;
    };
    Json body;
    try {
        if (!portus::utf8_valid(text)) return expectObject("undefined");
        body = Json::parse(text);
    } catch (const portus::JsonError&) {
        return expectObject("undefined");
    }
    if (!body.is_object()) return expectObject(typeName(body));
    for (const std::string field : fields) {
        const auto* value = body.find(field);
        if (!value) continue;
        check(field, *value, input.issues);
        input.patch.set(field, *value);
    }
    return input;
}

Json socketTaskPatch(const Json& payload) {
    auto patch = Json::object();
    for (const auto* field : {"status", "priority"}) {
        const auto* value = payload.find(field);
        if (!value) continue;
        if (!pmTrackedFieldAccepts(field, *value)) throw WriteError(std::string("invalid ") + field);
        patch.set(field, *value);
    }
    if (const auto& title = payload.at("title"); !title.as_string().empty()) patch.set("title", title);
    for (const auto* field : {"description", "dueDate"})
        if (const auto* value = payload.find(field)) patch.set(field, value->is_string() ? *value : Json());
    if (const auto* hours = payload.find("estimatedHours")) patch.set("estimatedHours", hours->is_number() ? *hours : Json());
    for (const auto* field : {"assignees", "labels", "blockedBy"})
        if (const auto& value = payload.at(field); value.is_array()) patch.set(field, textsOnly(value));
    return patch;
}

Json editTask(Services& services, const Json& task, Json patch) {
    const auto& id = task.at("id").as_string();
    const auto& projectId = task.at("projectId").as_string();
    if (const auto* description = patch.find("description")) patch.set("descriptionHash", pmDescriptionHash(*description));
    const bool entersReview = patch.at("status") == Json("review") && task.at("status") != Json("review");
    patch.set("dirtyFlag", 1);
    patch.set("localUpdatedAt", portus::iso_time(portus::now_ms()));
    Database database(services);
    database.transaction([&] {
        updateTask(database.connection(), Database::deadline(), id, patch);
        invalidateAnalytics(database.connection(), Database::deadline(), projectId);
    });
    if (entersReview)
        if (auto project = findProject(database.connection(), Database::deadline(), projectId))
            reviewLater(services, std::move(*project), {id});
    return readPmTask(database.connection(), Database::deadline(), id);
}
}
