#include "front.hpp"
#include <algorithm>
#include <set>
#include "portus/crypto.hpp"
#include "portus/id.hpp"
#include "portus/util.hpp"

namespace actio::screens::front {
namespace {
using portus::Json;
using portus::Reply;

constexpr std::size_t max_reads = 12, max_answer = 256 * 1024, max_body = 256 * 1024;
constexpr std::size_t max_connections = 500, max_acts = 200;
constexpr std::int64_t idle_ms = 60 * 60 * 1000, poll_ms = 30'000;
// A person filtering a list asks more often than a page that only watches.
constexpr double burst = 60, per_second = 4;

Reply say(const Json& body, int status = 200) { return privateJson(body, status); }
Reply refuse(int status, const char* error, std::string message = {}) {
    auto body = Json::object({{"error", error}});
    if (!message.empty()) body.set("message", std::move(message));
    return say(body, status);
}

// An unknown name is refused, so that a typing mistake shows.
bool only(const Json& object, std::initializer_list<std::string_view> names) {
    return object.is_object() && std::ranges::all_of(object.members(), [&](const auto& member) { return std::ranges::find(names, member.first) != names.end(); });
}

bool plainName(std::string_view name, std::size_t max) {
    return !name.empty() && name.size() <= max && std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'; });
}

Json inputOf(const Json& ask) { return ask.find("input") ? ask.at("input") : Json::object(); }

// The word a screen can put into its own language. The API's own sentence goes along as `message`.
const char* wordFor(int status) {
    switch (status) {
    case 400: case 413: case 422: return "invalid_input";
    case 401: return "unauthorized";
    case 403: return "not_allowed";
    case 404: return "not_found";
    case 409: return "conflict";
    default: return "unavailable";
    }
}

Json readOne(const Screen& screen, const Operation& operation, const Json& read, const std::string& known) {
    Json out = Json::object({{"key", read.at("key")}});
    const auto fail = [&](int status, std::string error, const std::string& message) {
        out.set("mark", "!" + error);
        out.set("state", known == "!" + error ? "same" : "failed");
        out.set("status", status);
        out.set("error", std::move(error));
        if (!message.empty()) out.set("message", message);
        return out;
    };
    const auto answer = operation.run(screen, inputOf(read));
    if (!answer.error.empty()) return fail(answer.status, wordFor(answer.status), answer.error);
    const auto text = answer.body.dump();
    if (text.size() > max_answer) return fail(413, "answer_too_large", {});
    const auto mark = portus::base64url_encode(portus::sha256(text)).substr(0, 32);
    out.set("mark", mark);
    out.set("state", mark == known ? "same" : "changed");
    if (mark != known) out.set("data", answer.body);
    return out;
}
}

Door::Door(std::function<std::int64_t()> clock) : clock_(std::move(clock)) {}

Reply Door::connect(const Screen& screen, const Json& ask) {
    if (!only(ask, {"contract", "page"}) || ask.at("page").as_string().size() > 200) return refuse(400, "invalid_body");
    if (ask.at("contract") != Json(contract)) {
        return say(Json::object({{"error", "contract_not_supported"}, {"contracts", Json::array({contract})}}), 409);
    }
    Json names[3] = {Json::array(), Json::array(), Json::array()};
    for (const auto& operation : operations()) names[int(operation.level)].push_back(operation.name);
    const auto now = clock_();
    const auto session = portus::uuidv4();
    {
        const std::lock_guard lock(mutex_);
        std::erase_if(connections_, [&](const auto& one) { return now - one.second.usedAt > idle_ms; });
        // A page that never says goodbye must not fill the memory. The one unused for longest gives way.
        if (connections_.size() >= max_connections)
            connections_.erase(std::ranges::min_element(connections_, {}, [](const auto& one) { return one.second.usedAt; }));
        connections_[session] = {.user = screen.call.principal.id, .usedAt = now, .left = burst, .acts = {}, .order = {}};
    }
    return say(Json::object({{"contract", contract}, {"session", session}, {"user", screen.call.principal.id},
        {"reads", names[0]}, {"writes", names[1]}, {"humans", names[2]},
        {"limits", Json::object({{"readsPerSync", max_reads}, {"burst", burst}, {"perSecond", per_second}, {"bodyBytes", max_body},
                                 {"answerBytes", max_answer}, {"idleMs", idle_ms}})}, {"nextInMs", poll_ms}, {"now", now}}));
}

std::optional<Reply> Door::enter(const Screen& screen, const Json& ask) {
    const auto now = clock_();
    const std::lock_guard lock(mutex_);
    const auto found = connections_.find(ask.at("session").as_string());
    if (found == connections_.end() || found->second.user != screen.call.principal.id || now - found->second.usedAt > idle_ms)
        return refuse(409, "not_connected");
    auto& connection = found->second;
    connection.left = std::min(burst, connection.left + double(std::max<std::int64_t>(0, now - connection.usedAt)) * per_second / 1000);
    connection.usedAt = now;
    if (connection.left < 1) {
        const auto wait = std::int64_t((1 - connection.left) / per_second * 1000) + 1;
        return say(Json::object({{"error", "too_fast"}, {"retryAfterMs", std::max<std::int64_t>(1000, wait)}}), 429);
    }
    connection.left -= 1;
    return std::nullopt;
}

Reply Door::sync(const Screen& screen, const Json& ask) {
    if (!only(ask, {"session", "reads", "known"})) return refuse(400, "invalid_body");
    if (auto refused = enter(screen, ask)) return *refused;
    const auto& reads = ask.at("reads").items();
    if (!ask.at("reads").is_array() || reads.size() > max_reads) return refuse(400, "invalid_body", "reads は " + std::to_string(max_reads) + " 件まで");
    std::set<std::string> keys;
    for (const auto& read : reads) {
        const auto& key = read.at("key").as_string();
        if (!only(read, {"key", "op", "input"}) || !plainName(key, 80) || !keys.insert(key).second) return refuse(400, "invalid_body", "key は英数字と - _ で、重ねない");
        const auto* operation = find(read.at("op").as_string());
        if (!operation || operation->level != Level::read) return refuse(403, "operation_not_listed", key);
        if (const auto problem = problemOf(*operation, inputOf(read)); !problem.empty()) return refuse(400, "invalid_body", key + ": " + problem);
    }
    auto results = Json::array();
    for (const auto& read : reads)
        results.push_back(readOne(screen, *find(read.at("op").as_string()), read, ask.at("known").at(read.at("key").as_string()).as_string()));
    return say(Json::object({{"results", std::move(results)}, {"nextInMs", poll_ms}, {"now", clock_()}}));
}

Reply Door::act(const Screen& screen, const Json& ask) {
    if (!only(ask, {"session", "requestId", "op", "input"})) return refuse(400, "invalid_body");
    if (auto refused = enter(screen, ask)) return *refused;
    const auto& request = ask.at("requestId").as_string();
    if (!plainName(request, 100)) return refuse(400, "invalid_body", "requestId は英数字と - _");
    const auto* operation = find(ask.at("op").as_string());
    if (!operation || operation->level == Level::read) return refuse(403, "operation_not_listed");
    const auto input = inputOf(ask);
    if (const auto problem = problemOf(*operation, input); !problem.empty()) return refuse(400, "invalid_input", problem);
    const auto what = std::string(operation->name) + '\n' + input.dump();
    const auto& session = ask.at("session").as_string();
    {
        const std::lock_guard lock(mutex_);
        const auto connection = connections_.find(session);
        if (connection == connections_.end()) return refuse(409, "not_connected");
        auto& [user, usedAt, left, acts, order] = connection->second;
        if (const auto before = acts.find(request); before != acts.end()) {
            if (before->second.what != what) return refuse(409, "request_id_reused");
            if (!before->second.answer) return refuse(409, "in_progress");
            auto again = *before->second.answer;
            again.set("repeated", true);
            return say(again, before->second.status);
        }
        // Only the newest requests can still be asked again: a page repeats its last one.
        if (order.size() >= max_acts) {
            acts.erase(order.front());
            order.erase(order.begin());
        }
        acts[request] = {.what = what, .answer = {}, .status = 200};
        order.push_back(request);
    }
    Answer done;
    try {
        done = operation->run(screen, input);
    } catch (...) {
        // Nobody knows how far it came. The page says so and the next try gets the same answer.
        done = {{}, "結果が分かりません", 500};
    }
    int status = 200;
    Json body;
    if (done.error.empty()) {
        body = done.body.is_object() ? done.body : Json::object({{"result", done.body}});
    } else {
        // A server error can come after the change was saved.
        const bool unknown = done.status >= 500;
        status = unknown ? 409 : done.status;
        body = Json::object({{"error", unknown ? "unknown" : wordFor(done.status)}, {"message", done.error}});
    }
    const std::lock_guard lock(mutex_);
    if (const auto connection = connections_.find(session); connection != connections_.end()) {
        if (const auto held = connection->second.acts.find(request); held != connection->second.acts.end()) {
            held->second.answer = body;
            held->second.status = status;
        }
    }
    return say(body, status);
}

Reply Door::close(const Screen& screen, const Json& ask) {
    if (!only(ask, {"session"})) return refuse(400, "invalid_body");
    const std::lock_guard lock(mutex_);
    const auto found = connections_.find(ask.at("session").as_string());
    const bool mine = found != connections_.end() && found->second.user == screen.call.principal.id;
    if (mine) connections_.erase(found);
    return say(Json::object({{"closed", mine}}));
}
}
