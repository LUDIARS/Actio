// Domain: web-frontend
#include "planning_guidance_form.hpp"
#include <algorithm>
#include <set>
#include "portus/crypto.hpp"
#include "portus/id.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"

namespace actio::screens {
namespace {
using portus::Json;
constexpr std::size_t most_points = 50, most_criteria = 50;

// A form field by name. A list with several choices sends its name once for each.
class Fields {
public:
    explicit Fields(std::string_view body) {
        for (const auto& pair : portus::split(body, '&')) {
            const auto equals = pair.find('=');
            if (equals == std::string::npos) continue;
            auto value = portus::percent_decode_form(std::string_view(pair).substr(equals + 1));
            // Without JavaScript a browser sends CRLF; both ways have to mean the same text.
            std::erase(value, '\r');
            if (portus::utf8_valid(value)) all_.emplace_back(portus::percent_decode_form(std::string_view(pair).substr(0, equals)), std::move(value));
        }
        std::ranges::stable_sort(all_, {}, &Field::first);
    }
    std::string one(const std::string& name) const {
        const auto found = std::ranges::equal_range(all_, name, {}, &Field::first);
        return found.empty() ? std::string() : found.front().second;
    }
    std::vector<std::string> many(const std::string& name) const {
        std::vector<std::string> values;
        for (const auto& [key, value] : std::ranges::equal_range(all_, name, {}, &Field::first)) values.push_back(value);
        return values;
    }
    Json json(const std::string& name) const {
        try {
            return Json::parse(one(name));
        } catch (const portus::JsonError&) {
            return {};
        }
    }
    std::size_t count(const std::string& name, std::size_t most) const {
        const auto number = portus::js_number(one(name));
        return number && *number > 0 ? std::min(static_cast<std::size_t>(std::min(*number, 1000.0)), most) : 0;
    }

private:
    using Field = std::pair<std::string, std::string>;
    std::vector<Field> all_;
};

Json lines(std::string_view text) {
    auto all = Json::array();
    for (const auto& line : portus::split(text, '\n')) all.push_back(line);
    return all;
}

std::string joined(const Json& list) {
    std::string all;
    for (std::size_t i = 0; i < list.items().size(); ++i) all += (i ? "\n" : "") + list.items()[i].as_string();
    return all;
}

Json tidyLines(const Json& list) {
    auto all = Json::array();
    for (const auto& line : list.items()) if (const auto text = portus::ecma_trim(line.as_string()); !text.empty()) all.push_back(text);
    return all;
}

Json with(Json object, std::string key, Json value) {
    object.set(std::move(key), std::move(value));
    return object;
}

bool holds(const Json& list, std::string_view text) {
    return std::ranges::any_of(list.items(), [&](const Json& entry) { return entry.as_string() == text; });
}

Json without(const Json& list, std::string_view text) {
    auto rest = Json::array();
    for (const auto& entry : list.items()) if (entry.as_string() != text) rest.push_back(entry);
    return rest;
}

const Json* find(const Json& list, std::string_view key, std::string_view value) {
    const auto found = std::ranges::find_if(list.items(), [&](const Json& entry) { return entry.at(key).as_string() == value; });
    return found == list.items().end() ? nullptr : &*found;
}

std::string shortMark(std::string_view text) { return portus::hex(portus::sha256(text)).substr(0, 16); }

std::string criterionMark(std::string_view text, std::string_view evidence) {
    return shortMark(std::string(text) + '\0' + std::string(evidence));
}

// The choice of a list, with what was stored but could not be offered. An untouched list keeps its stored order.
Json chosen(const Json& stored, const Json& absent, const std::vector<std::string>& picked) {
    std::set<std::string> before, now(picked.begin(), picked.end());
    for (const auto& id : stored.items()) if (!holds(absent, id.as_string())) before.insert(id.as_string());
    if (before == now) return stored.is_array() ? stored : Json::array();
    auto list = Json::array();
    for (const auto& id : picked) list.push_back(id);
    return list;
}

// A confirmation counts for the tasks as they are now. Confirming one condition after a task changed therefore takes
// back the others, and changing a condition or its evidence takes back its own.
Json readPoint(const Fields& fields, const std::string& name, const Json& tasks) {
    const auto was = fields.json(name + ".was");
    auto taskIds = chosen(was.at("tasks"), was.at("absent"), fields.many(name + ".tasks"));
    auto seen = taskIds == was.at("tasks") && was.at("seen").is_object() ? was.at("seen") : Json::object();
    struct Criterion { std::string text, evidence; bool verified = false, pressed = false; };
    std::vector<Criterion> criteria(fields.count(name + ".criteria", most_criteria));
    bool pressed = false;
    for (std::size_t i = 0; i < criteria.size(); ++i) {
        const auto key = name + '.' + std::to_string(i);
        auto& one = criteria[i];
        one.text = fields.one(key + ".text");
        one.evidence = fields.one(key + ".evidence");
        const auto before = fields.one(key + ".was");
        const bool wasVerified = before.starts_with('1'), ticked = !fields.one(key + ".verified").empty();
        const bool same = before.size() > 1 && before.substr(1) == criterionMark(one.text, one.evidence);
        const bool proven = !portus::ecma_trim(one.evidence).empty();
        one.pressed = ticked != wasVerified && (proven || !ticked);
        one.verified = ticked && proven && (same || !wasVerified);
        pressed = pressed || one.pressed;
    }
    if (pressed) {
        auto current = Json::object();
        for (const auto& task : tasks.items()) if (holds(taskIds, task.at("id").as_string())) current.set(task.at("id").as_string(), task.at("fingerprint"));
        const bool changed = std::ranges::any_of(taskIds.items(), [&](const Json& id) { return seen.at(id.as_string()) != current.at(id.as_string()); });
        if (changed) for (auto& one : criteria) one.verified = one.verified && one.pressed;
        seen = std::move(current);
    }
    auto list = Json::array();
    for (const auto& one : criteria) list.push_back(Json::object({{"text", one.text}, {"verified", one.verified}, {"evidence", one.evidence}}));
    return Json::object({{"id", fields.one(name + ".id")}, {"title", fields.one(name + ".title")}, {"phase", fields.one(name + ".phase")},
        {"taskIds", std::move(taskIds)}, {"dependsOn", chosen(was.at("after"), was.at("lost"), fields.many(name + ".after"))},
        {"criteria", std::move(list)}, {"taskFingerprints", std::move(seen)}});
}

// Without a definition of its own, a task offers what it already says.
Json definitionOf(const Json& definitions, const Json& tasks, const std::string& id) {
    if (const auto* own = find(definitions, "taskId", id)) return *own;
    const auto* task = find(tasks, "id", id);
    if (!task) return {};
    const auto& requirements = task->at("requirements").as_string();
    return Json::object({{"taskId", id}, {"outcome", task->at("description").as_string()},
        {"acceptance", requirements.empty() ? Json::array() : Json::array({requirements})}, {"outOfScope", Json::array()}});
}

Json readDefinitions(const Fields& fields) {
    auto all = fields.json("definitions");
    if (!all.is_array()) all = Json::array();
    const auto id = fields.one("definition.task");
    if (id.empty()) return all;
    const auto* own = find(all, "taskId", id);
    const auto shown = own ? *own : fields.json("definition.was");
    if (!shown.is_object()) return all;
    auto now = shown;
    if (const auto text = fields.one("definition.outcome"); text != shown.at("outcome").as_string()) now.set("outcome", text);
    for (const char* key : {"acceptance", "outOfScope"})
        if (const auto text = fields.one(std::string("definition.") + key); text != joined(shown.at(key))) now.set(key, lines(text));
    if (now == shown) return all;
    auto rest = Json::array();
    for (const auto& definition : all.items()) if (definition.at("taskId").as_string() != id) rest.push_back(definition);
    rest.push_back(std::move(now));
    return rest;
}

Json orNull(std::string text) { return text.empty() ? Json() : Json(std::move(text)); }

Html dropButton(std::string_view action, std::string_view label) {
    return html(R"(<button name="do" value="{}">{}</button>)", action, label);
}

Html definitionFields(const GuidanceForm& form, const Json& tasks) {
    const auto& definitions = form.input.at("definitions");
    Html lost, choices = html(R"(<option value="">タスクを選ぶ</option>)"), open;
    for (const auto& definition : definitions.items()) {
        const auto& id = definition.at("taskId").as_string();
        if (!find(tasks, "id", id)) lost += html("<p>参照できないタスク: {} {}</p>", id, dropButton("definition-drop:" + id, "計画から定義案を外す"));
    }
    for (const auto& task : tasks.items())
        choices += html(R"(<option value="{}" {}>{}</option>)", task.at("id").as_string(), selected(task.at("id").as_string() == form.task), task.at("title").as_string());
    if (const auto shown = definitionOf(definitions, tasks, form.task); find(tasks, "id", form.task))
        open = html(R"(<input type="hidden" name="definition.task" value="{}"><input type="hidden" name="definition.was" value="{}">
<label>届けたい変化・目的<textarea id="guidance-outcome" name="definition.outcome" maxlength="4000">
{}</textarea></label>
<label>受入条件（1行に1条件）<textarea id="guidance-acceptance" name="definition.acceptance">
{}</textarea></label>
<label>今回の対象外（1行に1項目）<textarea id="guidance-scope" name="definition.outOfScope">
{}</textarea></label>
<p>支援計画の定義案として保存します。評価結果の原案を既存タスクの要件へ転記できます。</p>)", form.task,
            find(definitions, "taskId", form.task) ? std::string() : shown.dump(), shown.at("outcome").as_string(), joined(shown.at("acceptance")), joined(shown.at("outOfScope")));
    return html(R"(<legend>バックログ定義の補佐</legend><input type="hidden" name="definitions" value="{}">{}<label>タスク<select id="guidance-task" name="task" data-auto>{}</select></label>{})",
        definitions.dump(), lost, choices, open);
}

Html criterionFields(const std::string& name, std::size_t point, std::size_t index, const Json& criterion) {
    const auto key = name + '.' + std::to_string(index);
    const auto &text = criterion.at("text").as_string(), &evidence = criterion.at("evidence").as_string();
    const bool verified = criterion.at("verified").as_bool();
    return html(R"(<div class="terpsichore-criterion"><input type="hidden" name="{}.was" value="{}">
<label>確認シナリオと期待結果<textarea id="{}.text" name="{}.text" maxlength="4000">
{}</textarea></label>
<label>確認証拠（記録・成果物への参照）<input id="{}.evidence" class="guidance-evidence" name="{}.evidence" maxlength="4000" placeholder=" " value="{}"></label>
<label class="terpsichore-inline"><input type="checkbox" name="{}.verified" value="1" {}>現在の成果物で確認済み</label>
{}</div>)", key, (verified ? "1" : "0") + criterionMark(text, evidence), key, key, text, key, key, evidence, key, checked(verified),
        dropButton("criterion-drop:" + std::to_string(point) + ':' + std::to_string(index), "条件を削除"));
}

Html pointFields(std::size_t index, const Json& point, const Json& points, const Json& tasks) {
    const auto name = "p" + std::to_string(index), number = std::to_string(index);
    const auto &id = point.at("id").as_string(), &title = point.at("title").as_string();
    const auto &taskIds = point.at("taskIds"), &after = point.at("dependsOn");
    Html offered, gone, others, criteria;
    auto absent = Json::array(), lost = Json::array();
    for (const auto& task : tasks.items()) {
        const auto& taskId = task.at("id").as_string();
        offered += html(R"(<option value="{}" {}>{} ({})</option>)", taskId, selected(holds(taskIds, taskId)), task.at("title").as_string(), task.at("status").as_string());
    }
    for (const auto& taskId : taskIds.items()) {
        if (find(tasks, "id", taskId.as_string())) continue;
        absent.push_back(taskId);
        gone += html("<p>参照できないタスク: {} {}</p>", taskId.as_string(), dropButton("task-drop:" + number + ':' + taskId.as_string(), "到達点から外す"));
    }
    for (const auto& other : points.items()) {
        const auto& otherId = other.at("id").as_string();
        if (otherId != id) others += html(R"(<option value="{}" {}>{}</option>)", otherId, selected(holds(after, otherId)), other.at("title").as_string());
    }
    for (const auto& other : after.items())
        if (other.as_string() == id || !find(points, "id", other.as_string())) lost.push_back(other);
    for (std::size_t i = 0; i < point.at("criteria").items().size(); ++i) criteria += criterionFields(name, index, i, point.at("criteria").items()[i]);
    const auto was = Json::object({{"tasks", taskIds}, {"absent", absent}, {"after", after}, {"lost", lost}, {"seen", point.at("taskFingerprints")}});
    const auto& phase = point.at("phase").as_string();
    return html(R"(<fieldset><legend>{}. {}</legend><input type="hidden" name="{}.id" value="{}"><input type="hidden" name="{}.was" value="{}"><input type="hidden" name="{}.criteria" value="{}">
<label>到達点<input id="{}.title" name="{}.title" maxlength="4000" value="{}"></label>
<label>段階<select name="{}.phase"><option value="provisional" {}>今回の暫定完成</option><option value="ux" {}>UXゴール</option></select></label>
<label>対応タスク（複数選択可）<select multiple name="{}.tasks">{}</select></label>{}
<label>先に達成する到達点（複数選択可）<select multiple name="{}.after">{}</select></label>
{}<button name="do" value="criterion-add:{}" {}>確認条件を追加</button>
{}</fieldset>)", index + 1, title.empty() ? "新しい到達点" : title, name, id, name, was.dump(), name, point.at("criteria").items().size(),
        name, name, title, name, selected(phase == "provisional"), selected(phase == "ux"), name, offered, gone, name, others,
        criteria, number, disabled(point.at("criteria").items().size() >= most_criteria), dropButton("point-drop:" + number, "到達点を削除"));
}

// "name:3:rest" as its parts; a missing number is past every list.
struct Action { std::string_view name; std::size_t first = 1000; std::string_view rest; };
Action actionOf(std::string_view text) {
    Action action{text.substr(0, text.find(':'))};
    if (action.name.size() == text.size()) return action;
    action.rest = text.substr(action.name.size() + 1);
    const auto number = action.rest.substr(0, action.rest.find(':'));
    if (!number.empty() && number.size() < 4 && std::ranges::all_of(number, [](char c) { return c >= '0' && c <= '9'; }))
        action.first = static_cast<std::size_t>(std::stoi(std::string(number)));
    return action;
}

Json without(const Json& list, std::size_t index) {
    auto rest = Json::array();
    for (std::size_t i = 0; i < list.items().size(); ++i) if (i != index) rest.push_back(list.items()[i]);
    return rest;
}
}

GuidanceForm readGuidanceForm(std::string_view body, const Json& tasks) {
    const Fields fields(body);
    auto points = Json::array();
    for (std::size_t i = 0; i < fields.count("points", most_points); ++i) points.push_back(readPoint(fields, "p" + std::to_string(i), tasks));
    const auto days = portus::js_number(fields.one("staleDays"));
    const auto deferred = fields.one("deferred");
    return {Json::object({{"projectId", orNull(fields.one("project"))}, {"sprintId", orNull(fields.one("sprintId"))},
        {"goal", Json::object({{"audience", fields.one("audience")}, {"outcome", fields.one("outcome")}, {"successSignal", fields.one("successSignal")}})},
        {"checkpoints", std::move(points)}, {"definitions", readDefinitions(fields)},
        {"deferred", deferred.empty() ? Json::array() : lines(deferred)}, {"staleDays", days ? Json(*days) : Json()}}), fields.one("task")};
}

bool reshape(GuidanceForm& form, std::string_view text) {
    const auto action = actionOf(text);
    auto points = form.input.at("checkpoints").items();
    const bool known = action.first < points.size();
    if (action.name == "point-add") {
        if (points.size() < most_points)
            points.push_back(Json::object({{"id", portus::uuidv4()}, {"title", "新しい到達点"}, {"phase", points.empty() ? "provisional" : "ux"},
                {"taskIds", Json::array()}, {"dependsOn", Json::array()}, {"criteria", Json::array()}, {"taskFingerprints", Json::object()}}));
    } else if (action.name == "point-drop") {
        if (known) {
            const auto id = points[action.first].at("id").as_string();
            points.erase(points.begin() + static_cast<std::ptrdiff_t>(action.first));
            for (auto& point : points) point.set("dependsOn", without(point.at("dependsOn"), id));
        }
    } else if (action.name == "criterion-add") {
        if (known && points[action.first].at("criteria").items().size() < most_criteria) {
            auto criteria = points[action.first].at("criteria");
            criteria.push_back(Json::object({{"text", ""}, {"verified", false}, {"evidence", ""}}));
            points[action.first].set("criteria", std::move(criteria));
        }
    } else if (action.name == "criterion-drop") {
        const auto split = action.rest.find(':');
        if (known && split != std::string_view::npos) {
            const auto inner = actionOf("x:" + std::string(action.rest.substr(split + 1)));
            points[action.first].set("criteria", without(points[action.first].at("criteria"), inner.first));
        }
    } else if (action.name == "task-drop") {
        const auto split = action.rest.find(':');
        if (known && split != std::string_view::npos) {
            points[action.first].set("taskIds", without(points[action.first].at("taskIds"), action.rest.substr(split + 1)));
            points[action.first].set("taskFingerprints", Json::object());
        }
    } else if (action.name == "definition-drop") {
        auto rest = Json::array();
        for (const auto& definition : form.input.at("definitions").items())
            if (definition.at("taskId").as_string() != action.rest) rest.push_back(definition);
        form.input.set("definitions", std::move(rest));
    } else {
        return false;
    }
    form.input.set("checkpoints", Json(std::move(points)));
    return true;
}

Json tidyGuidance(const Json& input) {
    auto goal = Json::object();
    for (const char* key : {"audience", "outcome", "successSignal"}) goal.set(key, portus::ecma_trim(input.at("goal").at(key).as_string()));
    auto definitions = Json::array();
    for (const auto& definition : input.at("definitions").items())
        definitions.push_back(with(with(definition, "acceptance", tidyLines(definition.at("acceptance"))), "outOfScope", tidyLines(definition.at("outOfScope"))));
    return with(with(with(input, "goal", std::move(goal)), "definitions", std::move(definitions)), "deferred", tidyLines(input.at("deferred")));
}

std::string guidanceMark(const Json& input) {
    // The API orders the keys as it likes, so the order must not matter here.
    const auto tidy = tidyGuidance(input);
    std::string text;
    const auto write = [&](const auto& self, const Json& value) -> void {
        if (value.is_object()) {
            auto members = value.members();
            std::ranges::sort(members, {}, &Json::Member::first);
            text += '{';
            for (const auto& [key, entry] : members) { text += portus::json_quote(key) + ':'; self(self, entry); }
            text += '}';
        } else if (value.is_array()) {
            text += '[';
            for (const auto& entry : value.items()) { self(self, entry); text += ','; }
            text += ']';
        } else {
            text += value.dump();
        }
    };
    write(write, tidy);
    return shortMark(text);
}

Html guidanceFields(const GuidanceForm& form, const Json& tasks, bool canEdit, bool unfold) {
    const auto& input = form.input;
    const auto& goal = input.at("goal");
    const auto& points = input.at("checkpoints");
    const auto off = disabled(!canEdit);
    Html list;
    for (std::size_t i = 0; i < points.items().size(); ++i) list += pointFields(i, points.items()[i], points, tasks);
    return html(R"html(<fieldset class="planning-form" {}><legend>UXゴール</legend>
<label>誰のためか<input id="guidance-audience" name="audience" maxlength="4000" value="{}"></label>
<label>どんな体験・変化を届けるか<textarea id="guidance-change" name="outcome" maxlength="4000">
{}</textarea></label>
<label>何を観測できれば達成か<textarea id="guidance-signal" name="successSignal" maxlength="4000">
{}</textarea></label>
<label>更新なしを確認する日数<input id="guidance-days" type="number" name="staleDays" min="1" max="90" value="{}"></label></fieldset>
<details id="guidance-definitions" {}><summary>タスクの定義案を整える</summary><fieldset {}>{}</fieldset></details>
<details id="guidance-points" {}><summary>暫定完成とUXゴールへの道筋を編集</summary><fieldset class="terpsichore-checkpoints" {}><legend>暫定完成からUXゴールへの道筋</legend>
<p>各到達点にタスクと確認シナリオを結びます。タスクが完了しても、体験の確認証拠が揃うまでは達成になりません。</p>
<input type="hidden" name="points" value="{}">{}
<button id="guidance-point-add" name="do" value="point-add" {}>到達点を追加</button></fieldset></details>
<label>今回残す課題（1行に1項目）<textarea id="guidance-deferred" name="deferred" {}>
{}</textarea></label>)html", off, goal.at("audience").as_string(), goal.at("outcome").as_string(), goal.at("successSignal").as_string(),
        input.at("staleDays").is_number() ? input.at("staleDays").dump() : std::string(), open(unfold), off, definitionFields(form, tasks), open(unfold), off,
        points.items().size(), list, disabled(points.items().size() >= most_points), off, joined(input.at("deferred")));
}
}
