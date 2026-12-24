// Domain: planning-support
#include "ledger_event.hpp"
#include <algorithm>
#include "../input/js_text.hpp"

namespace actio::plansupport {
namespace {
using portus::Json;

// ^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$
bool projectCode(std::string_view code) {
    const auto alphanumeric = [](char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); };
    return !code.empty() && code.size() <= 64 && alphanumeric(code[0])
        && std::ranges::all_of(code, [&](char c) { return alphanumeric(c) || c == '.' || c == '_' || c == '-'; });
}

std::string clip(const std::string& title) {
    const auto head = sliceUtf16(title, 200);
    return head == title ? title : head + "…";
}
}

Json sprintDecisionEvent(const Json& record, const std::string& callName, const Json& tasks, bool accepted,
                         const std::optional<std::string>& run) {
    const auto& project = record.at("projectId").as_string();
    if (!projectCode(project)) return {};
    const auto& items = tasks.items();
    std::string shown;
    for (std::size_t index = 0; index < std::min<std::size_t>(items.size(), 5); ++index)
        shown += (index ? "、" : "") + clip(items[index].at("title").as_string());
    if (items.size() > 5) shown += " ほか " + std::to_string(items.size() - 5) + " 件";
    const auto& id = record.at("id").as_string();
    return Json::object({{"event_key", "terpsichore:sprint-decision:" + id}, {"source", "terpsichore"}, {"kind", "sprint-decision"},
        {"project_code", project}, {"target_key", "terpsichore:" + id}, {"origin", "human"},
        {"summary", "Terpsichore がスプリントの実装を " + callName + " に委託した (" + std::to_string(items.size()) + " 件: " + shown + ")。"
            + (accepted ? "Cc が受け付けた (run " + run.value_or("不明") + ")" : std::string("Cc の受付結果は未確定"))}});
}
}
