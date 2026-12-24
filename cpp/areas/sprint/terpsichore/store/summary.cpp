// Domain: sprint-human-gates
#include "summary.hpp"
#include <vector>
#include "../../store/js_text.hpp"
#include "planning_unicode.hpp"

namespace actio::sprint {
using portus::Json;
namespace {
constexpr std::size_t titleLimit = 80;
constexpr std::size_t summaryLimit = 24000;

std::string shortTitle(const std::string& title) {
    auto trimmed = trimPlanningInput(title);
    const auto text = jsText(trimmed);
    return text.size() <= titleLimit ? trimmed : storedText(std::u16string_view(text).substr(0, titleLimit - 1)) + "…";
}

std::string statusLabel(const std::string& status) {
    static constexpr std::pair<const char*, const char*> labels[] = {
        {"open", "未着手"}, {"in_progress", "進行中"}, {"blocked", "ブロック"}, {"done", "完了"}, {"cancelled", "中止"}};
    for (const auto& [name, label] : labels)
        if (status == name) return label;
    return status;
}

std::string bullet(const Json& task) {
    std::string marks;
    if (task.at("executorType") == Json("human")) marks = "人の作業";
    if (task.at("category").as_string().contains("確認")) marks += marks.empty() ? "確認" : "・確認";
    auto meta = task.at("projectId").as_string();
    const auto status = statusLabel(task.at("status").as_string());
    if (!meta.empty() && !status.empty()) meta += "・";
    meta += status;
    const auto title = shortTitle(task.at("title").as_string());
    return (marks.empty() ? "- " + title : "- **【" + marks + "】" + title + "**") + " (" + meta + ")";
}

void append(std::string& text, const Json& tasks) {
    if (tasks.items().empty()) text += "- (タスクなし)";
    for (std::size_t i = 0; i < tasks.items().size(); ++i) text += (i ? "\n" : "") + bullet(tasks.items()[i]);
}
}

std::string dialogueSummary(const Json& snapshot) {
    std::string text;
    append(text, snapshot.at("tasks"));
    if (const auto notes = trimPlanningInput(snapshot.at("retrospective").as_string()); !notes.empty())
        text += "\n\n振り返り:\n" + notes;
    if (const auto& next = snapshot.at("nextPlan"); !next.is_null()) {
        text += "\n\n次スプリント " + next.at("sprint").at("name").as_string() + " のタスク:\n";
        append(text, next.at("tasks"));
    }
    const auto units = jsText(text);
    if (units.size() <= summaryLimit) return text;
    const std::string suffix = "\n（要約を省略しています。全対象・根拠は Actio で確認してください）";
    auto preview = std::u16string_view(units).substr(0, summaryLimit - jsText(suffix).size());
    if (preview.back() >= 0xd800 && preview.back() < 0xdc00) preview.remove_suffix(1);
    return storedText(preview) + suffix;
}
}
