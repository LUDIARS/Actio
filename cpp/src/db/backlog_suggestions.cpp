// Domain: sprint-human-gates
#include "backlog_suggestions.hpp"
#include <algorithm>
#include <functional>
#include <memory>
#include <set>
#include "planning_icu.hpp"
#include "planning_unicode.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:3a099af4 */
#include "../../contracts/backlog_suggestions_contract.hpp" /* augur-inject:contract-predicate:c84d99e9 */

namespace actio {
namespace {
struct Terms {
    std::vector<std::u16string> ordered;
    std::set<std::u16string, std::less<>> unique;

    void add(std::u16string_view value) {
        if (unique.emplace(value).second) ordered.emplace_back(value);
    }
};

using Regex = std::unique_ptr<URegularExpression, decltype(&uregex_close)>;

Regex titlePattern() {
    // Match a complete bracketed section first to reproduce the Node replacement with a space.
    constexpr std::u16string_view pattern =
        uR"(\[[^\]]*\]|[a-z0-9]{2,}|[\p{Script=Han}\p{Script=Hiragana}\p{Script=Katakana}]+)";
    UErrorCode status = U_ZERO_ERROR;
    Regex regex(uregex_open(pattern.data(), icuLength(pattern.size()), 0, nullptr, &status), &uregex_close);
    checkIcu(status);
    return regex;
}

Terms tokenize(std::string_view title, const Regex& pattern) {
    const auto normalized = normalizePlanningTitle(planningUtf16(title));
    if (normalized.empty()) return {};
    UErrorCode status = U_ZERO_ERROR;
    Regex regex(uregex_clone(pattern.get(), &status), &uregex_close);
    checkIcu(status);
    uregex_setText(regex.get(), normalized.c_str(), icuLength(normalized.size()), &status);
    checkIcu(status);
    Terms terms;
    while (uregex_findNext(regex.get(), &status)) {
        const auto begin = uregex_start(regex.get(), 0, &status);
        const auto end = uregex_end(regex.get(), 0, &status);
        checkIcu(status);
        const auto word = std::u16string_view(normalized).substr(
            static_cast<std::size_t>(begin), static_cast<std::size_t>(end - begin));
        if (word.front() == u'[') continue;
        if (word.front() <= 0x7f) {
            terms.add(word);
        } else {
            // Array.from counts code points, but String.slice uses UTF-16 code units.
            const auto points = std::ranges::count_if(word, [](char16_t unit) {
                return unit < 0xdc00 || unit > 0xdfff;
            });
            for (std::size_t i = 0; i + 1 < static_cast<std::size_t>(points); ++i) terms.add(word.substr(i, 2));
        }
    }
    checkIcu(status);
    return terms;
}

bool openTask(const portus::Json& task) {
    return task.at("status") != "done" && task.at("status") != "cancelled";
}
}

std::vector<BacklogSuggestion> suggestBacklogGroups(const portus::Json& tasks) { return ::augur::invoke_observed(::augur::ContractSpec{"C-79", "7f56f60a", "src/db/backlog_suggestions.cpp:68"}, actio::contracts::backlog_suggestions, [&]() -> std::vector<BacklogSuggestion> { /* augur-inject:contract-wrap:7f56f60a */
    const auto& rows = tasks.items();
    const auto pattern = titlePattern();
    std::vector<Terms> tokens;
    tokens.reserve(rows.size());
    for (const auto& task : rows)
        tokens.push_back(openTask(task) ? tokenize(task.at("title").as_string(), pattern) : Terms{});

    std::vector<BacklogSuggestion> result;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& left = rows[i];
        const auto& leftTerms = tokens[i];
        if (leftTerms.ordered.size() < 2) continue;
        for (std::size_t j = i + 1; j < rows.size(); ++j) {
            const auto& right = rows[j];
            const auto& rightTerms = tokens[j];
            if (rightTerms.ordered.size() < 2 || left.at("projectId") != right.at("projectId")) continue;
            if (!left.at("groupId").as_string().empty() && left.at("groupId") == right.at("groupId")) continue;
            std::vector<std::u16string> shared;
            std::size_t count = 0;
            for (const auto& term : leftTerms.ordered) {
                if (!rightTerms.unique.contains(term)) continue;
                ++count;
                if (shared.size() < 5) shared.push_back(term);
            }
            const auto total = leftTerms.ordered.size() + rightTerms.ordered.size() - count;
            if (count < 2 || count < total - count) continue;
            result.push_back({i, j, std::move(shared)});
            if (result.size() == 20) return result;
        }
    }
    return result;
}, tasks); /* augur-inject:contract-end:7f56f60a */ }

std::string backlogSuggestionsJson(const portus::Json& tasks, const std::vector<BacklogSuggestion>& suggestions) {
    const auto& rows = tasks.items();
    std::string json(1, '[');
    for (const auto& suggestion : suggestions) {
        if (json.size() > 1) json += ',';
        const auto ids = portus::Json::array({rows.at(suggestion.left).at("id"), rows.at(suggestion.right).at("id")});
        std::u16string reason = u"タイトルの共通語: ";
        for (std::size_t i = 0; i < suggestion.shared.size(); ++i) {
            if (i > 0) reason += u'、';
            reason += suggestion.shared[i];
        }
        json += R"({"ids":)" + ids.dump() + R"(,"reason":)" + quotePlanningReason(reason) + '}';
    }
    json += ']';
    return json;
}
}
