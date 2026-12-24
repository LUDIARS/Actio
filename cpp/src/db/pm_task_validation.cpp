// Domain: project-management
#include "pm_task_validation_write.hpp"
#include <algorithm>
#include <array>
#include "pm_resource_read.hpp"
#include "portus/id.hpp"
#include "write_input.hpp"
#include "portus/postgres_transaction.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:c9a6f52f */
#include "../../contracts/pm_task_validation.hpp" /* augur-inject:contract-predicate:fbccb5da */

namespace actio {
namespace {
using portus::Json;

bool includesOne(std::string_view text, const auto& patterns) {
    return std::ranges::any_of(patterns, [&](std::string_view pattern) { return text.contains(pattern); });
}

bool hasEstimateLabel(const Json& labels) {
    return std::ranges::any_of(labels.items(), [](const Json& label) {
        const std::string_view text(label.as_string());
        if (text.starts_with("size/") || text.starts_with("estimate/")) return true;
        return text.size() >= 2 && text.ends_with('h') && std::ranges::all_of(text.substr(0, text.size()-1),
            [](char c) { return c >= '0' && c <= '9'; });
    });
}
}

Json scorePmTask(const Json& task, std::string_view validatedAt) { return ::augur::invoke_observed(::augur::ContractSpec{"C-73", "dbe5f477", "src/db/pm_task_validation.cpp:28"}, actio::contracts::pm_task_validation, [&]() -> Json { /* augur-inject:contract-wrap:dbe5f477 */
    auto issues = Json::array();
    auto suggestions = Json::array();
    int score = 100;
    const auto flag = [&](std::string_view type, std::string_view message, std::string_view severity,
                          std::string_view suggestion, int penalty) {
        issues.push_back(Json::object({{"type", type}, {"message", message}, {"severity", severity}}));
        suggestions.push_back(suggestion);
        score -= penalty;
    };
    auto description = task.at("description").as_string();
    const auto length = utf16Length(description);
    for (auto& c : description)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    if (length == 0) flag("missing_description", "タスクの説明が未記入です", "error",
                          "タスクの目的・ゴールを記述してください", 30);
    else if (length < 50) flag("short_description", "要件が不十分です（50文字未満）", "warning",
                               "背景、手順、期待される結果を追記してください", 15);
    constexpr std::array acceptance{"完了条件", "acceptance criteria", "done when", "ac:", "## 完了", "## done"};
    if (length > 0 && !includesOne(description, acceptance))
        flag("missing_acceptance_criteria", "受入条件（完了条件）が記載されていません", "warning",
             "「完了条件」セクションを追加してください", 10);
    if (task.at("estimatedHours").as_number() == 0 && !hasEstimateLabel(task.at("labels")))
        flag("missing_estimate", "見積もり工数が設定されていません", "info",
             "見積もり工数またはサイズラベルを付与してください", 10);
    constexpr std::array dependencies{"depends on", "blocked by", "依存", "ブロック"};
    if (task.at("blockedBy").items().empty() && length > 100 && includesOne(description, dependencies))
        flag("unlinked_dependency", "依存関係が本文に記載されていますが、blockedBy が未設定です", "warning",
             "依存タスクを blockedBy フィールドにリンクしてください", 5);
    if (utf16Length(task.at("title").as_string()) < 5)
        flag("short_title", "タイトルが短すぎます", "warning", "具体的で分かりやすいタイトルに変更してください", 5);
    return Json::object({{"taskId", task.at("id")}, {"validatedAt", validatedAt}, {"score", score},
                         {"issues", std::move(issues)}, {"suggestions", std::move(suggestions)}});
}, task, validatedAt); /* augur-inject:contract-end:dbe5f477 */ }

Json validatePmTask(portus::DbConnection& connection, portus::DbDeadline deadline, std::string_view taskId) {
    return portus::run_postgres_transaction(connection, deadline, {}, [&](portus::PostgresTransaction&) {
        const auto task = readPmTask(connection, deadline, taskId);
        if (task.is_null()) return Json{};
        const auto previous = readPmTaskValidation(connection, deadline, taskId);
        const auto rows = connection.query({R"sql(
            SELECT to_char(CURRENT_TIMESTAMP AT TIME ZONE 'UTC', 'YYYY-MM-DD"T"HH24:MI:SS.MS"Z"')
            )sql", {}, 1}, deadline);
        const auto& time = rows.at(0).at(0).value();
        auto scored = scorePmTask(task, time);
        const auto retained = [&](std::string_view key) {
            return previous.at(key).is_null() ? "[]" : previous.at(key).dump();
        };
        connection.query({R"sql(
            INSERT INTO pm_task_validations
                (id, task_id, score, issues, suggestions, related_commits, test_files, validated_at)
            VALUES ($1, $2, $3::integer, $4::jsonb, $5::jsonb, $6::jsonb, $7::jsonb, $8)
            )sql", {portus::uuidv4(), taskId, scored.at("score").dump(), scored.at("issues").dump(),
                     scored.at("suggestions").dump(), retained("relatedCommits"), retained("testFiles"), time}, 0},
            deadline);
        return scored;
    });
}
}
