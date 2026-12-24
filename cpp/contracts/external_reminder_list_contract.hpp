// Domain: external-modules
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/db.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// Pending lists hold only pending reminders in ascending time; full lists descend.
inline const auto external_reminder_list = augur::post_only(
    [](const portus::Json& result, const portus::DbConnection&, portus::DbDeadline, std::string_view user,
       bool pendingOnly) {
        const auto& reminders = result.at("reminders").items();
        for (std::size_t i = 0; i < reminders.size(); ++i) {
            const auto& reminder = reminders[i];
            if (reminder.at("userId").as_string() != user) return false;
            if (pendingOnly && reminder.at("status") != portus::Json("pending")) return false;
            if (i == 0) continue;
            const auto& previous = reminders[i - 1].at("remindAt").as_string();
            const auto& current = reminder.at("remindAt").as_string();
            if (pendingOnly ? current < previous : current > previous) return false;
        }
        return true;
    });
}
