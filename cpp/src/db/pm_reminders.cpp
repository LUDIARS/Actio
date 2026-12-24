// Domain: project-management
#include "pm_reminders.hpp"
#include "all_rows.hpp"
#include <chrono>
#include <ctime>
#include <format>
#include <stdexcept>
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:fa250b65 */
#include "../../contracts/pm_reminder_settings.hpp" /* augur-inject:contract-predicate:456670d6 */

namespace actio {
namespace {
using portus::Json;

Json defaultSettings() {
    return Json::object({{"deadlineWarningDays", 3}, {"dailyCheckEnabled", true},
                         {"dailyCheckTime", "09:00"}, {"overdueCheckEnabled", true}});
}

bool validTime(std::string_view time) {
    if (time.size() != 5 || time[2] != ':') return false;
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    return digit(time[0]) && digit(time[1]) && digit(time[3]) && digit(time[4])
        && time.substr(0, 2) <= "23" && time.substr(3, 2) <= "59";
}

bool validSettings(const Json& settings) {
    return settings.members().size() == 4 && isInteger(settings.at("deadlineWarningDays"), 0, 30)
        && settings.at("dailyCheckEnabled").is_bool() && settings.at("overdueCheckEnabled").is_bool()
        && validTime(settings.at("dailyCheckTime").as_string());
}

std::chrono::sys_days localToday() {
    const auto now = std::time(nullptr);
    std::tm date{};
#ifdef _WIN32
    if (localtime_s(&date, &now) != 0) throw std::runtime_error("Cannot get local date");
#else
    if (!localtime_r(&now, &date)) throw std::runtime_error("Cannot get local date");
#endif
    using namespace std::chrono;
    return sys_days(year(date.tm_year + 1900) / static_cast<unsigned>(date.tm_mon + 1)
                                               / static_cast<unsigned>(date.tm_mday));
}

std::string dateText(std::chrono::sys_days day) {
    const std::chrono::year_month_day date(day);
    return std::format("{:04}-{:02}-{:02}", static_cast<int>(date.year()),
                       static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()));
}
}

Json pmReminderSettings(const Json& stored) { return ::augur::invoke_observed(::augur::ContractSpec{"C-71", "d5e0833f", "src/db/pm_reminders.cpp:52"}, actio::contracts::pm_reminder_settings, [&]() -> Json { /* augur-inject:contract-wrap:d5e0833f */
    auto settings = defaultSettings();
    for (const auto& [field, value] : stored.members()) settings.set(field, value);
    return validSettings(settings) ? settings : defaultSettings();
}, stored); /* augur-inject:contract-end:d5e0833f */ }

Json readPmReminders(portus::DbConnection& connection, portus::DbDeadline deadline,
                     std::string_view project) {
    if (project.empty() || project.contains('\0')) return {};
    const auto rows = connection.query({"SELECT reminder_settings FROM pm_projects WHERE id = $1", {project}, 1},
                                       deadline);
    if (rows.empty()) return {};
    const auto& stored = rows.front().at(0);
    return pmReminderSettings(stored ? Json::parse(*stored) : Json{});
}

Json updatePmReminders(portus::DbConnection& connection, portus::DbDeadline deadline,
                       std::string_view project, const Json& input) {
    if (project.empty() || project.contains('\0')) throw WriteError("Project not found", 404);
    if (!validSettings(input)) {
        // As in Node, a project that does not exist is reported before the body is judged.
        if (connection.query({"SELECT 1 FROM pm_projects WHERE id = $1", {project}, 1}, deadline).empty())
            throw WriteError("Project not found", 404);
        throw WriteError("Invalid request");
    }
    const auto rows = connection.query({R"sql(
        UPDATE pm_projects SET reminder_settings = $2::jsonb, updated_at = CURRENT_TIMESTAMP AT TIME ZONE 'UTC'
        WHERE id = $1 RETURNING id
        )sql", {project, input.dump()}, 1}, deadline);
    if (rows.empty()) throw WriteError("Project not found", 404);
    return input;
}

Json previewPmReminders(portus::DbConnection& connection, portus::DbDeadline deadline,
                        std::string_view project) {
    auto settings = readPmReminders(connection, deadline, project);
    if (settings.is_null()) return {};
    const auto day = localToday();
    const auto today = dateText(day);
    const auto end = dateText(day + std::chrono::days(static_cast<int>(settings.at("deadlineWarningDays").as_number())));
    const auto overdueEnabled = settings.at("overdueCheckEnabled").as_bool();
    auto warning = Json::array();
    auto overdue = Json::array();
    const auto rows = readAllRows(connection, deadline, R"sql(
        SELECT id, title, due_date FROM pm_tasks
        WHERE project_id = $1 AND status <> 'closed' AND due_date IS NOT NULL AND due_date <> ''
        )sql", {project});
    for (const auto& row : rows) {
        const auto& due = row.at(2).value();
        auto task = Json::object({{"id", row.at(0).value()}, {"title", row.at(1).value()}, {"dueDate", due}});
        if (due >= today && due <= end) warning.push_back(std::move(task));
        else if (overdueEnabled && due < today) overdue.push_back(std::move(task));
    }
    const auto warningCount = warning.items().size();
    const auto overdueCount = overdue.items().size();
    return Json::object({{"message", "Test reminder check"}, {"settings", std::move(settings)},
                         {"warningCount", warningCount}, {"overdueCount", overdueCount},
                         {"warningTasks", std::move(warning)}, {"overdueTasks", std::move(overdue)}});
}
}
