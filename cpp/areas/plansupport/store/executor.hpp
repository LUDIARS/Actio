// Domain: planning-support
#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace actio::plansupport {
struct Executor {
    std::string type = "human";
    std::optional<std::string> ai;
};
// Node's alignExecutorWithAssignee for a request that names no executor: an AI assignee executes the task, and
// moving it back to a person undoes only that alignment.
Executor alignExecutor(std::string_view assignee, std::string_view previousAssignee, const Executor& current);
}
