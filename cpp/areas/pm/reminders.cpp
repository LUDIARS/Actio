// Domain: project-management
#include "reminders.hpp"
#include <cmath>
#include <format>
#include "pm_reminders.hpp"
#include "text.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:ec1b794f */
#include "contracts/pm_project_reminders_contract.hpp" /* augur-inject:contract-predicate:d3d0a215 */

namespace actio::pm {
std::vector<Notification> projectReminders(const Project& project, std::int64_t now,
                                           const std::function<std::vector<portus::Json>()>& loadTasks) { return ::augur::invoke_observed(::augur::ContractSpec{"C-176", "e4280b75", "areas/pm/reminders.cpp:9"}, actio::contracts::pm_project_reminders, [&]() -> std::vector<Notification> { /* augur-inject:contract-wrap:e4280b75 */
    const auto settings = pmReminderSettings(project.reminderSettings);
    const auto& check = settings.at("dailyCheckTime").as_string();
    const auto local = localTime(now);
    if (std::format("{:02}:{:02}", local.minutes / 60, local.minutes % 60) < check) return {};

    const auto tasks = loadTasks();
    const auto last = addDays(local.date, static_cast<int>(settings.at("deadlineWarningDays").as_number()));
    std::vector<Notification> warnings, overdue;
    std::size_t closed = 0;
    for (const auto& task : tasks) {
        if (task.at("status") == portus::Json("closed")) {
            ++closed;
            continue;
        }
        const auto& due = task.at("dueDate").as_string();
        if (due.empty()) continue;
        const TaskRef ref{task.at("id").as_string(), project.id, task.at("title").as_string()};
        if (due < local.date) {
            if (settings.at("overdueCheckEnabled").as_bool()) overdue.push_back(deadlineNews(true, ref, due, local.date));
        } else if (due <= last) {
            warnings.push_back(deadlineNews(false, ref, due, local.date));
        }
    }
    auto news = std::move(warnings);
    const auto warned = news.size();
    news.insert(news.end(), overdue.begin(), overdue.end());
    if (settings.at("dailyCheckEnabled").as_bool()) {
        const auto rate = tasks.empty() ? 0.0 : std::floor(static_cast<double>(closed) / static_cast<double>(tasks.size()) * 100 + 0.5);
        news.push_back(dailyReport(project.id, project.name, local.date,
            std::format("完了 {}/{} ({:.0f}%)・納期間近 {} 件・納期超過 {} 件", closed, tasks.size(), rate, warned, overdue.size())));
    }
    return news;
}, project, now, loadTasks); /* augur-inject:contract-end:e4280b75 */ }
}
