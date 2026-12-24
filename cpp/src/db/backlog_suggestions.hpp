// Domain: sprint-human-gates
#pragma once
#include <vector>
#include "portus/json.hpp"

namespace actio {
struct BacklogSuggestion {
    std::size_t left;
    std::size_t right;
    std::vector<std::u16string> shared;
};

std::vector<BacklogSuggestion> suggestBacklogGroups(const portus::Json& tasks);
std::string backlogSuggestionsJson(const portus::Json& tasks, const std::vector<BacklogSuggestion>& suggestions);
}
