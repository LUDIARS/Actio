// Domain: notification-delivery
#include "templates.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include "portus/id.hpp"
#include "portus/util.hpp"
#include "support.hpp"
#include "write_input.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:9b42f2bd */
#include "contracts/apply_code_block_contract.hpp" /* augur-inject:contract-predicate:d3f04d53 */

namespace actio::collab {
namespace {
using portus::Json;

struct Builtin {
    std::string_view event, title, body;
};
constexpr std::array<Builtin, 7> builtins{{
    {"reservation.created", "「{title}」が予約されました", "{day} {period}限 - {room}"},
    {"reservation.updated", "予約「{title}」が変更されました", "変更内容: {day} {period}限 - {room}"},
    {"reservation.cancelled", "予約「{title}」がキャンセルされました", "{day} {period}限 の予約がキャンセルされました"},
    {"reservation.reminder", "【リマインド】{title} - {day} {period}限", "まもなく開始: {room} にて {minutes}分後"},
    {"schedule.confirmed", "新学期時間割が確定しました", "時間割が確定されました。確認してください。"},
    {"schedule.changed", "授業予定が変更されました", "{major} - {day} {period}限 ({changeType})"},
    {"sync.conflict", "予定が競合しています", "{day} {period}限: {conflictDetails}"},
}};

// The data Node renders when the request brings none.
const Json& sampleData() {
    static const auto data = Json::object({
        {"title", "テスト予約"}, {"day", 0}, {"period", 1}, {"room", "A101"}, {"major", "情報工学"},
        {"changeType", "変更"}, {"minutes", 15}, {"conflictDetails", "同一時間帯に2件の予定"},
        {"message", "テスト送信メッセージ"}});
    return data;
}

const std::string& templateDocument() {
    static const std::string document = "json_build_object('id', id, 'event', event, 'platform', platform, "
        "'title', title, 'body', body, 'useCodeBlock', use_code_block, 'codeBlockLang', code_block_lang, "
        "'isDefault', is_default, 'createdBy', created_by, 'createdAt', " + isoColumn("created_at")
        + ", 'updatedAt', " + isoColumn("updated_at") + ")";
    return document;
}

[[noreturn]] void missingTemplate() { throw WriteError("Template not found", 404); }

// JavaScript's Number(value) as far as it can name a weekday; NaN otherwise.
double toNumber(const Json& value) {
    if (value.is_number()) return value.as_number();
    if (value.is_bool()) return value.as_bool() ? 1 : 0;
    if (value.is_null()) return 0;
    const auto text = jsText(value);
    const std::string trimmed(portus::trim(text));
    if (trimmed.empty()) return 0;
    char* end = nullptr;
    const auto number = std::strtod(trimmed.c_str(), &end);
    return end == trimmed.c_str() + trimmed.size() ? number : std::nan("");
}

std::string dayText(const Json& value) {
    constexpr std::array<const char*, 7> labels{"月", "火", "水", "木", "金", "土", "日"};
    const auto day = toNumber(value);
    if (day >= 0 && day < 7 && std::trunc(day) == day) return labels.at(static_cast<std::size_t>(day));
    return jsText(value);
}

// The replacement text of String.prototype.replaceAll with a string pattern: $$, $&, $` and $' are special.
std::string expand(std::string_view replacement, std::string_view text, std::size_t at, std::size_t length) {
    std::string out;
    for (std::size_t i = 0; i < replacement.size(); ++i) {
        const char next = replacement[i] == '$' && i + 1 < replacement.size() ? replacement[i + 1] : '\0';
        if (next == '$') out += '$';
        else if (next == '&') out += text.substr(at, length);
        else if (next == '`') out += text.substr(0, at);
        else if (next == '\'') out += text.substr(at + length);
        else {
            out += replacement[i];
            continue;
        }
        ++i;
    }
    return out;
}

std::string replaceAll(std::string_view text, const std::string& pattern, std::string_view replacement) {
    std::string out;
    std::size_t start = 0;
    for (auto at = text.find(pattern); at != std::string_view::npos; at = text.find(pattern, start)) {
        out += text.substr(start, at - start);
        out += expand(replacement, text, at, pattern.size());
        start = at + pattern.size();
    }
    out += text.substr(start);
    return out;
}

Json rendered(std::string title, std::string body, bool codeBlock = false, Json language = {}) {
    return Json::object({{"title", std::move(title)}, {"body", std::move(body)}, {"useCodeBlock", codeBlock},
                         {"codeBlockLang", std::move(language)}});
}

// The exact platform first, then a template for all platforms, then the platform's template for any event.
Json findTemplate(Session db, std::string_view event, std::string_view platform) {
    return oneDocument(db.query("SELECT " + templateDocument() + R"sql( FROM notification_templates
        WHERE (event = $1 AND platform IN ($2, 'all')) OR (event = '*' AND platform = $2)
        ORDER BY CASE WHEN event = $1 AND platform = $2 THEN 0 WHEN event = $1 AND platform = 'all' THEN 1 ELSE 2 END,
            created_at, id LIMIT 1)sql", {event, platform}));
}
}

std::string substituteVars(std::string text, const Json& vars) {
    // dump() lists members in JavaScript's order, integer keys first.
    const auto ordered = Json::parse(vars.dump());
    for (const auto& [key, value] : ordered.members())
        text = replaceAll(text, '{' + key + '}', key == "day" ? dayText(value) : value.is_null() ? "" : jsText(value));
    return text;
}

std::string applyCodeBlock(const std::string& body, std::string_view language, std::string_view platform) { return ::augur::invoke_observed(::augur::ContractSpec{"C-145", "e9c9a4f2", "areas/collab/templates.cpp:120"}, actio::contracts::apply_code_block, [&]() -> std::string { /* augur-inject:contract-wrap:e9c9a4f2 */
    if (platform == "line") return "---\n" + body + "\n---";
    return "```" + std::string(platform == "slack" ? "" : language) + '\n' + body + "\n```";
}, body, language, platform); /* augur-inject:contract-end:e9c9a4f2 */ }

Json listTemplates(Session db) {
    return readList(db, {templateDocument(), "notification_templates WHERE TRUE", "created_at", "id", {}});
}

Json readTemplate(Session db, std::string_view id) {
    auto found = oneDocument(db.query("SELECT " + templateDocument() + " FROM notification_templates WHERE id = $1", {id}));
    if (found.is_null()) missingTemplate();
    return found;
}

Json createTemplate(Session db, std::string_view user, const Json& input) {
    const std::vector<std::optional<std::string>> values{
        portus::uuidv4(), columnText(input, "event"),
        truthy(input.at("platform")) ? textField(input, "platform") : "all",
        columnText(input, "title"), columnText(input, "body"), boolField(input, "useCodeBlock").value_or("false"),
        truthy(input.at("codeBlockLang")) ? textField(input, "codeBlockLang") : std::nullopt, std::string(user)};
    const std::string now(sql_now);
    const auto sql = "INSERT INTO notification_templates(id, event, platform, title, body, use_code_block, "
        "code_block_lang, is_default, created_by, created_at, updated_at) VALUES ($1, $2, $3, $4, $5, $6::boolean, $7, "
        "false, $8, " + now + ", " + now + ") RETURNING " + templateDocument();
    return oneDocument(db.query(sql, bindAll(values)));
}

Json updateTemplate(Session db, std::string_view id, const Json& input) {
    const std::vector<std::optional<std::string>> values{
        std::string(id), textField(input, "event"), textField(input, "platform"), textField(input, "title"),
        textField(input, "body"), boolField(input, "useCodeBlock"), input.find("codeBlockLang") ? "true" : "false",
        textField(input, "codeBlockLang")};
    const auto sql = "UPDATE notification_templates SET event = COALESCE($2, event), platform = COALESCE($3, platform), "
        "title = COALESCE($4, title), body = COALESCE($5, body), use_code_block = COALESCE($6::boolean, use_code_block), "
        "code_block_lang = CASE WHEN $7::boolean THEN $8 ELSE code_block_lang END, updated_at = " + std::string(sql_now)
        + " WHERE id = $1 RETURNING " + templateDocument();
    auto updated = oneDocument(db.query(sql, bindAll(values)));
    if (updated.is_null()) missingTemplate();
    return updated;
}

std::string deleteTemplate(Session db, std::string_view id) {
    const auto found = readTemplate(db, id);
    if (found.at("isDefault").as_bool()) throw WriteError("Cannot delete default template");
    db.query("DELETE FROM notification_templates WHERE id = $1", {id}, 0);
    return found.at("event").as_string();
}

Json previewTemplate(Session db, const Json& input) {
    const auto event = columnText(input, "event");
    const auto platform = truthy(input.at("platform")) ? *textField(input, "platform") : "generic";
    const auto& vars = truthy(input.at("sampleData")) ? input.at("sampleData") : sampleData();
    if (const auto custom = findTemplate(db, event, platform); !custom.is_null()) {
        const bool codeBlock = custom.at("useCodeBlock").as_bool();
        const auto& language = custom.at("codeBlockLang");
        auto body = substituteVars(custom.at("body").as_string(), vars);
        if (codeBlock) body = applyCodeBlock(body, language.as_string(), platform);
        return rendered(substituteVars(custom.at("title").as_string(), vars), std::move(body), codeBlock, language);
    }
    if (const auto found = std::ranges::find(builtins, event, &Builtin::event); found != builtins.end())
        return rendered(substituteVars(std::string(found->title), vars), substituteVars(std::string(found->body), vars));
    return rendered("通知: " + event, vars.dump());
}
}
