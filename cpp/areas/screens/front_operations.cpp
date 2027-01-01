// The operations of the task screens. Each asks the API that every other caller uses and shapes the answer for a screen:
// whatever a screen would have to work out from names, owners or times arrives as a field.
#include <algorithm>
#include <cmath>
#include "front.hpp"
#include "portus/text.hpp"
#include "portus/url.hpp"
#include "portus/util.hpp"
#include "task_pull_requests.hpp"

namespace actio::screens::front {
namespace {
using portus::Json;
using Kind = Field::Kind;

const std::vector<std::string_view> statuses{"open", "in_progress", "blocked", "done", "cancelled"};
const std::vector<std::string_view> priorities{"low", "medium", "high", "critical"};
const std::vector<std::string_view> kinds{"task", "goal", "issue"};

std::string taskAddress(const Json& input) { return "/api/tasks/" + portus::percent_encode_component(input.at("id").as_string()); }

// Where the deadline stands now, by the day in Japan. A finished task is never late.
std::string_view dueOf(const Json& task, std::int64_t now) {
    const auto& status = task.at("status").as_string();
    const auto at = portus::parse_iso8601_ms(task.at("deadline").as_string());
    if (!at) return "none";
    if (status == "done" || status == "cancelled") return "closed";
    if (*at < now) return "late";
    const auto days = [](std::int64_t ms) { return std::chrono::floor<std::chrono::days>(std::chrono::milliseconds(ms + 9 * 60 * 60 * 1000)).count(); };
    const auto ahead = days(*at) - days(now);
    return ahead == 0 ? "today" : ahead < 7 ? "week" : "later";
}

Json forScreen(const Json& task, const Principal& reader, std::int64_t now) {
    auto shown = Json::object();
    for (const auto* name : {"id", "title", "status", "priority", "kind", "deadline", "estimatedMinutes", "executorType", "aiExecutor",
                             "creatorType", "publicHidden", "createdAt", "updatedAt", "completedAt"}) shown.set(name, task.at(name));
    auto categories = Json::array();
    for (const auto& part : portus::split(task.at("category").as_string(), ','))
        if (const auto name = portus::trim(part); !name.empty()) categories.push_back(name);
    shown.set("categories", std::move(categories));
    shown.set("category", task.at("category"));
    shown.set("due", dueOf(task, now));
    // An AI member answers for the task when the assignee is "ai:<name>".
    const auto& assignee = task.at("assigneeId").as_string();
    shown.set("aiOwner", assignee.starts_with("ai:") && assignee.size() > 3 ? Json(assignee.substr(3)) : Json());
    shown.set("critical", task.at("isCriticalPath").as_bool());
    shown.set("cycle", task.at("criticalPathError") == Json("cycle"));
    shown.set("pullRequests", pullRequestFacts(task.at("pluginPayload")));
    // The API decides again when it is asked. These only keep a button away that it would refuse.
    const bool owns = task.at("ownerId") == Json(reader.id);
    shown.set("canEdit", owns || task.at("assigneeId") == Json(reader.id) || (reader.role == "admin" && !task.at("teamId").is_null()));
    shown.set("canDelete", owns && task.at("sprintId").is_null());
    return shown;
}

Answer listTasks(const Screen& screen, const Json& input) {
    std::string at = "/api/tasks";
    const auto add = [&](std::string_view name, std::string_view value) { at = withQuery(at, name, value); };
    for (const auto* name : {"q", "category", "assignee", "cursor"}) add(name, input.at(name).as_string());
    const auto either = [&](const char* name, std::string_view usual) { return input.at(name).as_string().empty() ? std::string(usual) : input.at(name).as_string(); };
    const auto status = either("status", "all"), kind = either("kind", "task");
    if (status == "active") add("status", "open,in_progress,blocked");
    else if (status != "all") add("status", status);
    // The API knows "all" as a kind, but leaves it out of its own default.
    add("kind", kind);
    add("scope", either("scope", "owned"));
    add("sort", either("sort", "personal"));
    add("limit", either("size", "50"));
    auto answer = screen.get(at);
    if (!answer.error.empty()) return answer;
    const auto& tasks = answer.body.at("tasks");
    const auto now = portus::now_ms();
    auto shown = Json::array();
    for (const auto& task : tasks.items()) {
        auto row = forScreen(task, screen.call.principal, now);
        auto waits = Json::array();
        for (const auto& blocker : task.at("blockedBy").items()) {
            const auto found = std::ranges::find_if(tasks.items(), [&](const Json& other) { return other.at("id") == blocker; });
            waits.push_back(found == tasks.items().end() ? Json("一覧外のタスク") : found->at("title"));
        }
        row.set("waitsFor", std::move(waits));
        shown.push_back(std::move(row));
    }
    const auto& next = answer.body.at("nextCursor");
    answer.body = Json::object({{"tasks", std::move(shown)}, {"more", next.is_string()}, {"next", next}});
    return answer;
}

Answer one(const Screen& screen, Answer answer) {
    if (!answer.error.empty()) return answer;
    const auto task = answer.body.at("task");
    auto shown = forScreen(task, screen.call.principal, portus::now_ms());
    for (const auto* name : {"description", "requirements", "publicSummary"}) shown.set(name, task.at(name));
    answer.body = Json::object({{"task", std::move(shown)}});
    return answer;
}

Answer showTask(const Screen& screen, const Json& input) { return one(screen, screen.get(taskAddress(input))); }

Json changesOf(const Json& input) {
    auto changes = Json::object();
    for (const auto& [name, value] : input.members()) {
        if (name == "id") continue;
        // The API empties a value with null only.
        changes.set(name, value.is_string() && value.as_string().empty() ? Json() : value);
    }
    return changes;
}

Answer createTask(const Screen& screen, const Json& input) { return one(screen, screen.send("POST", "/api/tasks", changesOf(input))); }

Answer editTask(const Screen& screen, const Json& input) {
    const auto changes = changesOf(input);
    if (changes.members().empty()) return {{}, "変える項目がありません", 400};
    return one(screen, screen.send("PATCH", taskAddress(input), changes));
}

Answer deleteTask(const Screen& screen, const Json& input) {
    auto answer = screen.send("DELETE", taskAddress(input), Json::object());
    if (answer.status == 409) answer.error = "スプリントに入っているタスクは削除できません。先にスプリントから外してください";
    return answer;
}

// What a person fills in, for a new task and for a change. Only what is sent changes, and null empties a value.
std::vector<Field> taskFields(bool creating) {
    return {{"title", Kind::text, 500, creating}, {"description", Kind::text, 100'000, false, true}, {"requirements", Kind::text, 100'000, false, true},
            {.name = "status", .kind = Kind::choice, .choices = statuses}, {.name = "priority", .kind = Kind::choice, .choices = priorities},
            {.name = "kind", .kind = Kind::choice, .choices = kinds}, {"category", Kind::text, 200, false, true}, {"deadline", Kind::when, 40, false, true},
            {"estimatedMinutes", Kind::integer, 1'000'000, false, true}, {.name = "executorType", .kind = Kind::choice, .choices = {"human", "ai"}},
            {"aiExecutor", Kind::text, 128, false, true}, {"publicHidden", Kind::flag}, {"publicSummary", Kind::text, 1000, false, true}};
}

std::vector<Field> withId(std::vector<Field> fields) {
    fields.insert(fields.begin(), {"id", Kind::text, 200, true});
    return fields;
}

std::vector<Operation> table() {
    auto listStatuses = statuses;
    listStatuses.insert(listStatuses.end(), {"active", "all"});
    auto listKinds = kinds;
    listKinds.push_back("all");
    return {
        {"tasks.list", Level::read, "タスクの一覧。本文は入らない",
         {{.name = "kind", .kind = Kind::choice, .choices = listKinds}, {.name = "scope", .kind = Kind::choice, .choices = {"owned", "assigned", "all"}},
          {.name = "status", .kind = Kind::choice, .choices = listStatuses}, {.name = "sort", .kind = Kind::choice, .choices = {"personal", "priority"}},
          {"q"}, {"category"}, {"assignee"}, {"cursor", Kind::text, 2000},
          // A choice and not a number, because a screen keeps what was picked as text.
          {.name = "size", .kind = Kind::choice, .choices = {"50", "100", "200"}}}, listTasks},
        {"tasks.show", Level::read, "タスク 1 件の全文", {{"id", Kind::text, 200, true}}, showTask},
        {"tasks.categories", Level::read, "自分のタスクで使っているカテゴリ", {}, [](const Screen& screen, const Json&) { return screen.get("/api/tasks/categories"); }},
        {"tasks.create", Level::write, "タスクを作る", taskFields(true), createTask},
        {"tasks.edit", Level::write, "タスクの、送った項目だけを変える", withId(taskFields(false)), editTask},
        {"tasks.delete", Level::human, "タスクを消す。元に戻せない", {{"id", Kind::text, 200, true}}, deleteTask},
    };
}

Json schemaOf(const Field& field) {
    Json schema = Json::object();
    const bool textual = field.kind == Kind::text || field.kind == Kind::when || field.kind == Kind::choice;
    // The format has no word for null, so only the "" that empties a text shows here.
    schema.set("type", textual ? "string" : field.kind == Kind::integer ? "integer" : "boolean");
    if (field.kind == Kind::choice) {
        auto choices = Json::array();
        for (const auto choice : field.choices) choices.push_back(choice);
        schema.set("enum", std::move(choices));
    } else if (textual) {
        if (field.required) schema.set("minLength", 1);
        schema.set("maxLength", field.max);
    } else if (field.kind == Kind::integer) {
        schema.set("minimum", 0);
        schema.set("maximum", field.max);
    }
    return schema;
}
}

std::string_view nameOf(Level level) { return level == Level::read ? "read" : level == Level::write ? "write" : "human"; }

const std::vector<Operation>& operations() {
    static const auto all = table();
    return all;
}

const Operation* find(std::string_view name) {
    const auto found = std::ranges::find(operations(), name, &Operation::name);
    return found == operations().end() ? nullptr : &*found;
}

Json describe() {
    auto all = Json::object();
    for (const auto& operation : operations()) {
        auto required = Json::array();
        auto properties = Json::object();
        for (const auto& field : operation.fields) {
            if (field.required) required.push_back(field.name);
            properties.set(std::string(field.name), schemaOf(field));
        }
        auto input = Json::object({{"type", "object"}, {"additionalProperties", false}});
        if (!required.items().empty()) input.set("required", std::move(required));
        input.set("properties", std::move(properties));
        all.set(std::string(operation.name), Json::object({{"level", nameOf(operation.level)}, {"about", operation.about}, {"input", std::move(input)}}));
    }
    return Json::object({{"format", "ludiars-ui/1"}, {"kind", "operations"}, {"name", "actio"}, {"contract", contract}, {"operations", std::move(all)}});
}

std::string problemOf(const Operation& operation, const Json& input) {
    if (!input.is_object()) return "input は項目の集まり";
    for (const auto& [name, value] : input.members()) {
        const auto field = std::ranges::find(operation.fields, name, &Field::name);
        if (field == operation.fields.end()) return "知らない項目: " + name;
        const auto& text = value.as_string();
        if (field->clears && (value.is_null() || (value.is_string() && text.empty() && field->kind != Kind::integer))) continue;
        const auto size = portus::utf16_length(text);
        bool fits = false;
        switch (field->kind) {
        case Kind::text: fits = value.is_string() && !text.contains('\0') && size <= field->max && !(field->required && portus::ecma_trim(text).empty()); break;
        case Kind::when: fits = value.is_string() && size <= field->max && portus::parse_iso8601_ms(text); break;
        case Kind::choice: fits = value.is_string() && std::ranges::find(field->choices, text) != field->choices.end(); break;
        case Kind::flag: fits = value.is_bool(); break;
        case Kind::integer: fits = value.is_number() && value.as_number() >= 0 && value.as_number() <= double(field->max) && std::trunc(value.as_number()) == value.as_number(); break;
        }
        if (!fits) return name + " の値が使えない";
    }
    for (const auto& field : operation.fields) if (field.required && !input.find(field.name)) return std::string(field.name) + " が無い";
    return {};
}
}
