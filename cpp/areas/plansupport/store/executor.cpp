#include "executor.hpp"

namespace actio::plansupport {
namespace {
std::string_view callName(std::string_view id) { return id.starts_with("ai:") ? id.substr(3) : std::string_view(); }
}

Executor alignExecutor(std::string_view assignee, std::string_view previousAssignee, const Executor& current) {
    if (const auto name = callName(assignee); !name.empty()) return {"ai", std::string(name)};
    const auto previous = callName(previousAssignee);
    if (!previous.empty() && current.type == "ai" && current.ai == previous) return {};
    return current;
}
}
