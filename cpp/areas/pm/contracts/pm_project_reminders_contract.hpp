// Domain: project-management
#pragma once
#include <algorithm>
#include "augur/contract_runtime.hpp"

namespace actio::contracts {
// Every reminder carries its date, so the outbox sends it at most once a day.
inline const auto pm_project_reminders = augur::post_only([](const auto& news, const auto& project, std::int64_t, const auto&) {
    return std::ranges::all_of(news, [&](const auto& item) {
        return item.taskId ? item.dedupeKey.contains(":" + *item.taskId + ":") : item.dedupeKey.contains(":" + project.id + ":");
    });
});
}
