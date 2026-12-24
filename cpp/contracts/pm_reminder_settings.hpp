// Domain: project-management
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto pm_reminder_settings = augur::post_only(
    [](const portus::Json& result, const portus::Json& stored) {
        const auto& days = result.at("deadlineWarningDays");
        return result.members().size() == 4 && days.is_number() && days.as_number() >= 0
            && days.as_number() <= 30 && result.at("dailyCheckEnabled").is_bool()
            && result.at("overdueCheckEnabled").is_bool() && result.at("dailyCheckTime").is_string()
            && (!stored.is_null() || (days.as_number() == 3 && result.at("dailyCheckTime").as_string() == "09:00"
                && result.at("dailyCheckEnabled").as_bool() && result.at("overdueCheckEnabled").as_bool()));
    });
}
