// Domain: chat-integration
#include "intake_store.hpp"
#include <algorithm>
#include <optional>
#include "discussion.hpp"
#include "outbox.hpp"
#include "portus/crypto.hpp"
#include "portus/util.hpp"
#include "text.hpp"
#include "triggers.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:a90f652e */
#include "contracts/intake_contract.hpp" /* augur-inject:contract-predicate:119e45e6 */

namespace actio::chat {
namespace {
using portus::Json;

std::string joined(const std::vector<std::string>& lines, std::string_view separator) {
    std::string result;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i) result += separator;
        result += lines[i];
    }
    return result;
}

const std::string& orElse(const std::string& value, const std::string& fallback) { return value.empty() ? fallback : value; }

// JavaScript's `a ?? b` for a field that may be absent.
const Json& nullish(const Json& value, const Json& fallback) { return value.is_null() ? fallback : value; }

void storeIntake(Tx& tx, const Json& intake, std::int64_t now) {
    tx.put(textAt(intake, "teamId"), "intake", textAt(intake, "id"), intake, now, textAt(intake, "state"),
           intake.at("revision").as_number());
}

std::string reviewText(const Json& review) {
    if (review.is_null())
        return "内容の妥当性審査を実行できません。Actioの受付画面で目的・変更範囲・完了条件を補い、確認理由を記入してください。";
    static const std::string missing = "未記載";
    std::vector<std::string> lines{"確認案: " + textAt(review, "title"), "目的: " + orElse(textAt(review, "purpose"), missing),
                                   "変更: " + orElse(textAt(review, "change"), missing), "完了条件:"};
    for (const auto& entry : review.at("acceptance").items()) lines.push_back("・" + entry.as_string());
    lines.emplace_back("確認事項:");
    for (const auto& entry : review.at("questions").items()) lines.push_back("・" + entry.as_string());
    for (const auto& entry : review.at("concerns").items()) lines.push_back("検討: " + entry.as_string());
    lines.emplace_back("補足はこのスレッドへ。内容確認後、Actioの受付画面で確定してください。");
    return joined(lines, "\n");
}
}

Json requireIntakeInformation(const Json& review) { return ::augur::invoke_observed(::augur::ContractSpec{"C-264", "cca3059b", "areas/chat/intake_store.cpp:51"}, actio::chat::contracts::intake_information, [&]() -> Json { /* augur-inject:contract-wrap:cca3059b */
    auto questions = Json::array();
    const auto ask = [&](const Json& question) {
        const auto& asked = questions.items();
        if (asked.size() < 20 && std::ranges::find(asked, question) == asked.end()) questions.push_back(question);
    };
    if (trimmed(textAt(review, "purpose")).empty()) ask("何のための変更か、目的を教えてください。");
    if (trimmed(textAt(review, "change")).empty()) ask("変更する内容・範囲を教えてください。");
    if (review.at("acceptance").items().empty()) ask("完了と判断できる条件を教えてください。");
    for (const auto& question : review.at("questions").items()) ask(question);
    return with(review, {{"questions", questions}});
}, review); /* augur-inject:contract-end:cca3059b */ }

void IntakeStore::receive(const Json& message, const Received& options, std::int64_t now) {
    const auto& team = textAt(message, "teamId");
    const auto& messageId = textAt(message, "id");
    const auto& request = message.at("intakeRequest");
    const auto& backlog = options.backlogChannel;
    records_.transaction(team, [&](Tx& tx) {
        const auto prior = tx.get(team, "message", messageId);
        if (!prior.is_null() && prior.dump() == message.dump()) return;
        tx.put(team, "message", messageId, message, now);
        const auto candidates = tx.all(team, "intake");
        const auto& id = message.at("id");
        const auto found = std::ranges::find_if(candidates, [&](const Json& intake) {
            return intake.at("messageId") == id || intake.at("sourceMessageId") == id
                || intake.at("threadId") == message.at("channelId");
        });
        // A null object stands for "no intake yet"; its fields read as null.
        const Json existing = found == candidates.end() ? Json() : *found;
        if (message.at("bot").as_bool() && request.is_null() && existing.at("sourceMessageId") != id) return;
        std::optional<std::string> command;
        if (message.at("channelId") == backlog)
            command = request.is_null() ? backlogCommand(textAt(message, "content")) : textAt(request, "text");
        const bool deleted = message.at("deleted").as_bool();
        if (existing.is_null() && (!options.allowNew || !command || deleted
            || textAt(message, "occurredAt") < options.enabledAt)) return;
        const auto sourceId = nullish(existing.at("sourceMessageId"), request.at("target").at("messageId"));
        if (existing.is_null()) {
            const auto duplicate = std::ranges::find_if(candidates, [&](const Json& intake) {
                return nullish(intake.at("sourceMessageId"), intake.at("messageId")) == nullish(sourceId, id);
            });
            if (duplicate != candidates.end()) {
                enqueue(tx, team, "intake-duplicate:" + messageId, messageOperation(backlog, textAt(message, "url")
                    + "\nこの投稿は受付済みです（" + firstUnits(textAt(*duplicate, "id"), 8)
                    + "）。既存の確認スレッドに補足してください。"), now);
                return;
            }
        }
        const auto intakeId = existing.is_null()
            ? portus::hex(portus::sha256(team + ':' + messageId)).substr(0, 32) : textAt(existing, "id");
        const auto rootId = nullish(existing.at("messageId"), id);
        // Rebuild from the current bodies so that edits and deletions leave no stale private text in the intake.
        auto messages = tx.all(team, "message");
        std::erase_if(messages, [&](const Json& entry) {
            const bool source = entry.at("id") == sourceId;
            return (entry.at("bot").as_bool() && entry.at("intakeRequest").is_null() && !source)
                || entry.at("deleted").as_bool()
                || !(source || entry.at("id") == rootId
                     || (truthy(existing.at("threadId")) && entry.at("channelId") == existing.at("threadId")));
        });
        std::ranges::stable_sort(messages, earlier);
        const auto locate = [&](const Json& wanted) {
            return std::ranges::find_if(messages, [&](const Json& entry) { return entry.at("id") == wanted; });
        };
        const auto root = locate(rootId);
        const auto source = sourceId.is_null() ? root : locate(sourceId);
        std::vector<std::string> parts;
        for (const auto& entry : messages) {
            const auto& own = entry.at("intakeRequest");
            const auto& text = entry.at("id") == sourceId || own.is_null() ? textAt(entry, "content") : textAt(own, "text");
            if (!text.empty()) parts.push_back(text);
        }
        const auto content = joined(parts, "\n\n");
        const bool sourceDeleted = root == messages.end() || source == messages.end();
        if (existing.at("state") == "registered") {
            // The confirmed task is a snapshot written by a person; the source view still follows edits and deletions.
            storeIntake(tx, with(existing, {{"content", content}, {"review", nullptr}, {"sourceDeleted", sourceDeleted}}), now);
            return;
        }
        const bool tooLong = utf16Length(content) > 24000;
        auto intake = Json::object({{"id", intakeId}, {"teamId", team}, {"channelId", backlog}, {"messageId", rootId},
            {"threadId", existing.at("threadId")}, {"revision", existing.at("revision").as_number() + 1}, {"content", content}});
        if (truthy(sourceId)) intake.set("sourceMessageId", sourceId);
        intake = with(std::move(intake), {{"sourceDeleted", sourceDeleted}, {"state", tooLong ? "needs_review" : "checking"},
            {"review", nullptr}, {"reviewedRevision", nullptr},
            {"reviewError", tooLong ? Json("会話が審査上限を超えています。内容を整理して人間が確認してください") : Json()},
            {"taskId", nullptr}, {"confirmedBy", nullptr}});
        storeIntake(tx, intake, now);
        if (!existing.is_null()) return;
        auto name = command->empty() ? std::string("バックログ内容確認") : *command;
        name = firstUnits(name.substr(0, name.find('\n')), 80);
        enqueue(tx, team, "intake-thread:" + intakeId, Json::object({{"kind", "thread"}, {"channelId", backlog},
            {"messageId", messageId}, {"intakeId", intakeId}, {"name", name}}), now);
        const auto& url = source == messages.end() ? textAt(message, "url") : textAt(*source, "url");
        enqueue(tx, team, "intake-received:" + intakeId, messageOperation(backlog, "受付 " + intakeId.substr(0, 8)
            + ": 内容確認用のスレッドを作成します。不足情報への回答・補足は、そのスレッドへ投稿してください。\n元投稿: " + url), now);
    });
}

void IntakeStore::review(std::string_view team, std::string_view id, double revision, const Json& value,
                         const Json& error, std::int64_t now) {
    const auto review = value.is_null() ? Json() : requireIntakeInformation(value);
    records_.transaction(team, [&](Tx& tx) {
        const auto intake = tx.get(team, "intake", id);
        if (intake.is_null() || intake.at("revision") != Json(revision) || intake.at("state") == "registered") return;
        const auto* state = review.at("questions").items().empty() ? "needs_review" : "needs_information";
        storeIntake(tx, with(intake, {{"review", review}, {"reviewedRevision", revision}, {"reviewError", error},
                                      {"state", state}}), now);
        if (truthy(intake.at("threadId"))) enqueue(tx, team, "intake-review:" + std::string(id) + ':' + Json(revision).dump(),
            messageOperation(textAt(intake, "threadId"), reviewText(review)), now);
    });
}

std::string IntakeStore::confirm(std::string_view team, std::string_view id, std::string_view actor, const Json& input,
                                 std::int64_t now, bool requireLeader) {
    const auto at = portus::iso_time(now);
    std::optional<std::string> deadline;
    if (input.at("deadline").is_string()) deadline = isoTime(parseTime(textAt(input, "deadline")).value());
    // This is the one chat transaction that writes a task, so it takes the task lock too.
    return records_.transaction(team, [&](Tx& tx) {
        const auto intake = tx.get(team, "intake", id);
        if (intake.is_null()) throw ChatError("受付が見つかりません", 404);
        const auto member = tx.query("SELECT role FROM team_members WHERE team_id=$1 AND user_id=$2", {team, actor});
        if (requireLeader && (member.empty() || member.front().at(0) != "leader"))
            throw ChatError("確定にはチームリーダー権限が必要です", 403);
        requireRevision(intake.at("revision").as_number(), input.at("revision").as_number());
        if (truthy(intake.at("taskId"))) return textAt(intake, "taskId");
        if (intake.at("sourceDeleted").as_bool())
            throw ChatError("元投稿が削除されています。新しい投稿から登録してください");
        const auto optional = [&](const char* key) -> portus::DbText {
            return input.at(key).is_string() ? portus::DbText(textAt(input, key)) : std::nullopt;
        };
        const auto assignee = optional("assigneeId"), project = optional("projectId");
        if (assignee && tx.query("SELECT 1 FROM team_members WHERE team_id=$1 AND user_id=$2", {team, assignee}).empty())
            throw ChatError("担当者がチームに所属していません", 400);
        if (project) {
            const auto rows = tx.query("SELECT team_ids FROM project_refs WHERE code=$1 AND removed_at IS NULL", {project});
            auto teams = rows.empty() ? Json() : Json::parse(rows.front().at(0).value());
            if (teams.is_string()) teams = Json::parse(teams.as_string());
            if (std::ranges::find(teams.items(), Json(team)) == teams.items().end())
                throw ChatError("プロジェクトがチームに所属していません", 400);
        }
        const auto taskId = "chat-" + std::string(id);
        const auto& title = textAt(input, "title");
        const auto& note = textAt(input, "reviewNote");
        const auto description = textAt(input, "purpose") + "\n\n" + textAt(input, "change");
        std::vector<std::string> criteria;
        for (const auto& entry : input.at("acceptance").items()) criteria.push_back("- " + entry.as_string());
        const auto requirements = joined(criteria, "\n") + "\n\n確認理由: " + note;
        const auto sourceRef = std::string(team) + ':' + std::string(id);
        const portus::DbText due = deadline ? portus::DbText(*deadline) : std::nullopt;
        tx.run("INSERT INTO tasks(id,owner_id,assignee_id,project_id,team_id,lane,title,description,requirements,status,"
               "priority,deadline,source,source_ref,creator_type,kind,created_at,updated_at) "
               "VALUES($1,$2,$3,$4,$5,'backlog',$6,$7,$8,'open','medium',$9,'chat-intake',$10,'human','task',$11,$12)",
               {taskId, actor, assignee, project, team, title, description, requirements, due, sourceRef, at, at});
        storeIntake(tx, with(intake, {{"state", "registered"}, {"taskId", taskId}, {"confirmedBy", actor}}), now);
        tx.put(team, "intake-confirmation", id, Json::object({{"actor", actor}, {"input", input}, {"at", at}}), now);
        const auto notice = "バックログに登録しました: " + title + "\nタスク: " + taskId + '\n';
        if (truthy(intake.at("threadId"))) enqueue(tx, team, "intake-confirmed:" + std::string(id),
            messageOperation(textAt(intake, "threadId"), notice + note), now);
        enqueue(tx, team, "intake-confirmed-public:" + std::string(id),
            messageOperation(textAt(intake, "channelId"), notice + "受付: " + firstUnits(id, 8)), now);
        return taskId;
    }, TaskLock::Exclusive);
}
}
