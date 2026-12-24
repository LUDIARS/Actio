// Domain: planning-support
#pragma once
#include <string>
#include "augur/contract_runtime.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
// Work without a done task is never awaiting or completed, and only a confirmation completes it.
inline const auto implementation_state = augur::post_only(
    [](const std::string& result, const portus::Json&, const portus::Json& tasks, bool confirmed) {
        if (tasks.items().empty()) return result == "unregistered";
        bool done = true;
        for (const auto& task : tasks.items()) done = done && task.at("status") == portus::Json("done");
        if (result == "completed") return done && confirmed;
        return result == "awaiting_confirmation" ? done && !confirmed : result != "unregistered";
    });
}
