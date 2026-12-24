// Domain: sprint-human-gates
#include "contracts.hpp"
#include <algorithm>
#include "input.hpp"
#include "write_input.hpp"

namespace actio::sprint {
using portus::Json;
namespace {
Json revisionFields(const Json& body) {
    return Json::object({{"expectedRevision", wholeNumber(body, "expectedRevision", 0, 9007199254740991.0)},
                         {"sourceFingerprint", sourceFingerprint(body)}, {"reason", trimmedText(body, "reason", 4000)}});
}
}

bool isPhaseAction(const Json& value) {
    return std::ranges::any_of(phaseActions, [&](const char* action) { return value == Json(action); });
}

Json parseContext(const Json& body) {
    requireObject(body, {"expectedRevision", "sourceFingerprint", "reason", "retrospective", "nextSprintId"});
    auto result = revisionFields(body);
    result.set("retrospective", plainText(body, "retrospective", 20000));
    const auto* next = body.find("nextSprintId");
    if (!next) throw WriteError("入力内容を確認してください: nextSprintId");
    result.set("nextSprintId", next->is_null() ? Json() : Json(identity(*next, "nextSprintId")));
    return result;
}

Json parseDecision(const Json& body, std::string_view eventPrefix) {
    requireObject(body, {"expectedRevision", "sourceFingerprint", "reason", "eventId", "action", "taskIds"});
    auto result = revisionFields(body);
    result.set("eventId", std::string(eventPrefix) + identity(body.at("eventId"), "eventId"));
    if (!isPhaseAction(body.at("action"))) throw WriteError("入力内容を確認してください: action");
    result.set("action", body.at("action"));
    if (const auto* ids = body.find("taskIds")) {
        if (!ids->is_array() || ids->items().size() > 5000) throw WriteError("入力内容を確認してください: taskIds");
        auto parsed = Json::array();
        for (const auto& id : ids->items()) parsed.push_back(identity(id, "taskIds"));
        result.set("taskIds", std::move(parsed));
    }
    return result;
}
}
