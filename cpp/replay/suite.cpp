// Domain: service-runtime
#include "suite.hpp"
#include <algorithm>
#include <chrono>
#include <optional>
#include <span>
#include <thread>
#include "backend.hpp"
#include "normalize.hpp"
#include "actio/numeric.hpp"
#include "portus/net.hpp"
#include "portus/util.hpp"
#include "socket.hpp"
#include "sign.hpp"
#include "stand_in.hpp"

namespace actio::replay {
namespace {
using namespace std::chrono_literals;
using portus::Json;

Json parsed(const std::string& text) {
    try { return Json::parse(text); } catch (const portus::JsonError&) { return text; }
}

// "tasks.0.id" in an answer.
Json reach(const Json& value, std::string_view path) {
    const auto dot = path.find('.');
    const auto head = path.substr(0, dot);
    Json found;
    if (value.is_array()) {
        for (std::size_t i = 0; i < value.items().size(); ++i) if (std::to_string(i) == head) found = value.items()[i];
    } else {
        found = value.at(head);
    }
    return dot == std::string_view::npos ? found : reach(found, path.substr(dot + 1));
}

bool ordered(std::string_view query) { return portus::to_lower(query).contains("order by"); }

Json put(const Json& value, std::span<const std::string> place, const Json& found) {
    if (place.empty()) return found;
    if (value.is_array()) {
        auto items = value.items();
        auto& item = items.at(requireNumber<std::size_t>(place.front()));
        item = put(item, place.subspan(1), found);
        return items;
    }
    auto out = value;
    out.set(place.front(), put(value.at(place.front()), place.subspan(1), found));
    return out;
}

std::string withoutNumbers(std::string text) {
    for (std::size_t at = 0; (at = text.find("<uuid ", at)) != std::string::npos; ++at) text.erase(at + 5, text.find('>', at) - at - 5);
    return text;
}

class Player {
public:
    Player(const Json& record, const Surroundings& around) : record_(record), around_(around), begun_(portus::now_ms()) {
        for (const auto& [name, exchanges] : record.at("mocks").members()) standIns_.push_back(std::make_unique<StandIn>(loop_.loop(), name, exchanges));
        std::map<std::string, std::string> env{{"HOME", around.folder.string()}, {"TZ", "UTC"}, {"ACTIO_LOCAL_MODE", "1"}, {"DATABASE_URL", around.databaseUrl},
            {"DB_DIALECT", "postgres"}, {"SECRETS_PROVIDER", "env"}, {"NODE_ENV", "development"}, {"FRONTEND_URL", "http://127.0.0.1:17881"}};
        for (const auto& [name, value] : record.at("env").members()) env[name] = value.as_string();
        for (const auto& service : standIns_) env[service->name()] = service->url();
        backend_ = std::make_unique<Backend>(around.program, around.folder, std::move(env));
        known_.emplace_back(backend_->origin(), "<actio>");
        for (const auto& service : standIns_) known_.emplace_back(service->url(), '<' + service->name() + '>');
        normalize_.emplace(begun_, known_);
    }

    Outcome run() {
        for (const auto& step : record_.at("steps").items()) {
            const auto place = std::to_string(outcome_.requests++);
            const auto result = step.find("ws") ? command(step) : request(step);
            // A decided difference has marks of its own, so that its extra UUIDs move no later number.
            const auto shown = step.find("differs") ? Normalizer(begun_, known_)(result) : (*normalize_)(result);
            const auto& method = step.at("method").as_string();
            compare(step.find("name") ? step.at("name").as_string() : step.find("ws") ? "WS " + step.at("ws").as_string()
                    : (method.empty() ? "GET" : method) + ' ' + step.at("path").as_string(), step.at("expect"), shown, {"steps", place, "expect"});
        }
        if (const auto wait = record_.at("settleMs").as_number(); wait > 0) settle(static_cast<int>(wait));
        leave();
        auto pushes = (*normalize_)(pushed_);
        backend_->stop();
        const auto& tables = record_.at("tables").items();
        for (std::size_t i = 0; i < tables.size(); ++i) rows(tables[i], std::to_string(i));
        compare("WebSocket の通知", record_.at("pushes"), pushes, {"pushes"});
        for (const auto& service : standIns_) {
            const auto& expected = record_.at("calls").at(service->name());
            const auto came = service->compared();
            std::vector<std::string> wanted, found;
            for (const auto& call : expected.items()) wanted.push_back(withoutNumbers(canonical(call)));
            for (const auto& call : came) found.push_back(withoutNumbers(canonical(Normalizer(begun_, known_)(call))));
            auto calls = Json::array();
            // The numbers of the marks follow this order as well.
            for (const auto at : inOrderOf(wanted, found)) calls.push_back(came[at]);
            compare("外部への要求 " + service->name(), expected, (*normalize_)(calls), {"calls", service->name()});
        }
        return std::move(outcome_);
    }

private:
    void compare(const std::string& name, const Json& expected, Json actual, std::vector<std::string> place) {
        if (expected.find("digest")) actual = digest(actual);
        std::string text;
        for (const auto& one : differences(expected, actual)) text += "\n    " + one;
        if (text.empty()) return;
        outcome_.wrong.push_back(name + text);
        outcome_.found.emplace_back(std::move(place), std::move(actual));
    }

    // Puts the values kept from earlier answers into "{{task}}".
    std::string fill(std::string text) const {
        for (std::size_t at = 0; (at = text.find("{{", at)) != std::string::npos;) {
            const auto end = text.find("}}", at);
            const auto known = end == std::string::npos ? saved_.end() : saved_.find(text.substr(at + 2, end - at - 2));
            if (known == saved_.end()) { ++at; continue; }
            text.replace(at, end + 2 - at, known->second);
            at += known->second.size();
        }
        return text;
    }

    void keep(const Json& step, Json& body) {
        for (const auto& [name, path] : step.at("save").members()) {
            const auto value = reach(body, path.as_string());
            saved_[name] = value.is_string() ? value.as_string() : value.dump();
        }
        for (const auto& path : step.at("volatile").items()) mask(body, path.as_string());
    }

    Json request(const Json& step) {
        portus::FetchRequest request{.return_redirects = true};
        if (const auto& method = step.at("method").as_string(); !method.empty()) request.method = method;
        bool typed = false;
        for (const auto& [name, value] : step.at("headers").members()) {
            typed = typed || portus::to_lower(name) == "content-type";
            request.headers.emplace_back(name, fill(value.as_string()));
        }
        if (const auto* made = step.find("signed")) {
            const auto time = std::to_string(portus::now_ms() / 1000 - static_cast<std::int64_t>(made->at("age").as_number()));
            for (const auto& name : made->at("fill").items())
                request.headers.emplace_back(name.as_string(), name == Json("x-signature-timestamp") ? time
                    : signEd25519(made->at("seed").as_string(), time + made->at("raw").as_string()));
        }
        if (const auto* body = step.find("body")) {
            request.body = fill(body->is_string() ? body->as_string() : body->dump());
            if (!typed) request.headers.emplace_back("Content-Type", "application/json");
        }
        const auto reply = portus::fetch(backend_->origin() + fill(step.at("path").as_string()), request);
        auto body = parsed(reply.body);
        keep(step, body);
        std::vector<std::string> compared{"content-type"};
        if (const auto* chosen = step.find("compareHeaders")) {
            compared.clear();
            for (const auto& name : chosen->items()) compared.push_back(name.as_string());
        }
        auto headers = Json::object();
        for (const auto& name : compared) {
            auto value = reply.headers.combined(name);
            if (value) {
                *value = portus::to_lower(*value);
                if (const auto semicolon = value->find(';'); semicolon != std::string::npos && value->ends_with("charset=utf-8")
                    && portus::trim(std::string_view(*value).substr(semicolon + 1)) == "charset=utf-8") value->resize(semicolon);
            }
            headers.set(name, value ? Json(*value) : Json());
        }
        return Json::object({{"status", reply.status}, {"headers", std::move(headers)},
                             {"body", step.at("ignoreBody").as_bool() ? Json("(比較しない)") : std::move(body)}});
    }

    Json command(const Json& step) {
        const auto& name = step.at("ws").as_string();
        const bool connecting = name == "connect";
        if (connecting || !socket_) {
            leave();
            const auto path = connecting && step.find("path") ? fill(step.at("path").as_string()) : "/ws";
            socket_ = std::make_unique<Socket>(loop_.loop(), "ws" + backend_->origin().substr(4) + path);
        }
        auto body = socket_->connected();
        if (!connecting) {
            const auto dot = name.find('.');
            body = socket_->ask(Json::object({{"type", "module_request"}, {"module", name.substr(0, dot)}, {"action", name.substr(dot + 1)},
                                              {"payload", Json::parse(fill(step.at("payload").dump()))}}));
        }
        keep(step, body);
        return Json::object({{"status", "ws"}, {"body", std::move(body)}});
    }

    void leave() {
        if (!socket_) return;
        for (auto& message : socket_->pushed()) pushed_.push_back(std::move(message));
        socket_.reset();
    }

    // Waits, and then until no stand-in was asked anything for a second.
    void settle(int least) {
        std::this_thread::sleep_for(std::chrono::milliseconds(least));
        const auto total = [&] {
            std::size_t sum = 0;
            for (const auto& service : standIns_) sum += service->asked();
            return sum;
        };
        std::optional<std::size_t> last;
        for (int round = 0; round < 30 && last != total(); ++round) {
            last = total();
            std::this_thread::sleep_for(1s);
        }
    }

    void rows(const Json& table, const std::string& place) {
        const auto& query = table.at("query").as_string();
        const auto deadline = std::chrono::steady_clock::now() + 60s;
        auto& db = around_.db;
        const auto run = [&](const std::string& text) { return db.query({text, {}, portus::db_max_rows}, deadline); };
        // Read through a cursor, because one answer holds only so many rows.
        db.begin(deadline);
        run("SET LOCAL TimeZone = 'UTC'");
        run("DECLARE compared CURSOR FOR SELECT to_jsonb(q)::text FROM (" + (query.find_first_of(" \n") == std::string::npos ? "SELECT * FROM " + query : query) + ") q");
        std::vector<Json> found;
        while (true) {
            const auto part = run("FETCH 500 FROM compared");
            if (part.empty()) break;
            for (const auto& row : part) found.push_back(Json::parse(row.at(0).value()));
        }
        db.commit(deadline);
        for (auto& row : found) for (const auto& path : table.at("volatile").items()) mask(row, path.as_string());
        if (!ordered(query)) {
            std::vector<std::pair<std::string, Json>> keyed;
            for (auto& row : found) keyed.emplace_back(withoutNumbers(Normalizer(begun_, known_)(row).dump()), std::move(row));
            std::ranges::stable_sort(keyed, {}, &std::pair<std::string, Json>::first);
            std::ranges::transform(keyed, found.begin(), [](auto& entry) { return std::move(entry.second); });
        }
        auto shown = Json::array();
        for (const auto& row : found) shown.push_back((*normalize_)(row));
        compare("行 " + query, table.at("rows"), shown, {"tables", place, "rows"});
    }

    const Json& record_;
    const Surroundings& around_;
    const std::int64_t begun_;
    portus::LoopThread loop_;
    std::vector<std::unique_ptr<StandIn>> standIns_;
    std::unique_ptr<Backend> backend_;
    std::vector<std::pair<std::string, std::string>> known_;
    std::optional<Normalizer> normalize_;
    std::map<std::string, std::string> saved_;
    std::unique_ptr<Socket> socket_;
    Json pushed_ = Json::array();
    Outcome outcome_;
};
}

std::string rewrite(Json record, const Outcome& outcome) {
    for (const auto& [place, found] : outcome.found) record = put(record, place, found);
    const auto lines = [](const Json& list) {
        std::string text;
        for (const auto& item : list.items()) text += (text.empty() ? "[\n" : ",\n") + item.dump();
        return text.empty() ? "[]" : text + "\n]";
    };
    std::string text;
    for (const auto& [name, value] : record.members()) {
        text += (text.empty() ? "{" : ",\n") + portus::json_quote(name) + ": ";
        if (value.is_array()) {
            text += lines(value);
        } else if (name == "calls" || name == "mocks") {
            std::string lists;
            for (const auto& [service, list] : value.members()) lists += (lists.empty() ? "" : ",\n") + portus::json_quote(service) + ": " + lines(list);
            text += '{' + lists + '}';
        } else {
            text += value.dump();
        }
    }
    return text + "}\n";
}

Outcome play(const Json& record, const Surroundings& around) { return Player(record, around).run(); }
}
