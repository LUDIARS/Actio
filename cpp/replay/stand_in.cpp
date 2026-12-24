// Domain: service-runtime
#include "stand_in.hpp"
#include <algorithm>
#include <array>
#include <thread>
#include "normalize.hpp"
#include "portus/util.hpp"

namespace actio::replay {
namespace {
using portus::Json;
// What the client library writes on its own, which differed between Node and C++.
constexpr std::array<std::string_view, 7> unheard{"host", "connection", "accept-encoding", "user-agent", "content-length", "accept-language", "sec-fetch-mode"};

Json parsed(const std::string& text) {
    try { return Json::parse(text); } catch (const portus::JsonError&) { return text; }
}

std::string filled(std::string text, std::string_view mark, std::string_view value) {
    for (std::size_t at = 0; (at = text.find(mark, at)) != std::string::npos; at += value.size()) text.replace(at, mark.size(), value);
    return text;
}
}

StandIn::StandIn(portus::EventLoop& loop, std::string name, const Json& exchanges) : name_(std::move(name)) {
    for (const auto& one : exchanges.items())
        exchanges_.push_back({one, loose(one.at("method").as_string() + ' ' + one.at("path").as_string()), loose(one.at("body").as_string())});
    portus::HttpServerOptions options;
    for (const char* method : {"GET", "POST", "PUT", "PATCH", "DELETE"})
        options.routes.emplace_back(method, "/{rest:*}", [this](portus::RequestContext& request) { return answer(request); });
    options.routing.strict_paths = true;
    options.worker_threads = 8;
    server_ = std::make_unique<portus::HttpServer>(loop, std::move(options));
    url_ = "http://127.0.0.1:" + std::to_string(server_->listen(0));
}

StandIn::~StandIn() {
    ending_ = true;
    server_->close();
}

std::size_t StandIn::asked() {
    const std::lock_guard lock(mutex_);
    return asked_;
}

std::vector<Json> StandIn::compared() {
    const std::lock_guard lock(mutex_);
    return compared_;
}

portus::Reply StandIn::answer(const portus::RequestContext& request) {
    const auto address = loose(request.method + ' ' + request.target), body = loose(request.body);
    Json recorded;
    {
        const std::lock_guard lock(mutex_);
        ++asked_;
        // The next answer to the same request, or its last one again. Then the same for the address alone, whose body held
        // something that every run makes anew.
        auto found = exchanges_.end();
        for (const bool whole : {true, false}) {
            for (auto one = exchanges_.begin(); one != exchanges_.end() && (found == exchanges_.end() || found->used); ++one)
                if (one->address == address && (!whole || one->body == body)) found = one;
            if (found != exchanges_.end()) break;
        }
        if (found != exchanges_.end()) {
            found->used = true;
            recorded = found->recorded;
        }
        if (!recorded.find("compared") || recorded.at("compared").as_bool()) {
            auto headers = Json::object();
            for (const auto& [name, value] : request.headers.all()) {
                auto lower = portus::to_lower(name);
                if (std::ranges::find(unheard, lower) == unheard.end()) headers.set(std::move(lower), value);
            }
            compared_.push_back(Json::object({{"method", request.method}, {"path", request.target}, {"headers", std::move(headers)}, {"body", parsed(request.body)}}));
        }
    }
    if (recorded.is_null()) return portus::json(Json::object({{"error", "not in the record"}}), 404);
    const auto& reply = recorded.at("reply");
    const auto pause = reply.is_null() ? std::int64_t{60'000} : static_cast<std::int64_t>(recorded.at("delayMs").as_number());
    for (const auto until = portus::now_ms() + pause; portus::now_ms() < until && !ending_ && !request.client_disconnected();)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    auto text = filled(placeTimes(reply.at("text").as_string(), portus::now_ms()), "<<" + name_ + ">>", url_);
    std::vector<std::string_view> named;
    const auto whole = request.target + ' ' + request.body;
    for (const auto& [at, id] : uuids(whole)) if (std::ranges::find(named, id) == named.end()) named.push_back(id);
    for (std::size_t i = 0; i < named.size(); ++i) text = filled(std::move(text), "<<uuid " + std::to_string(i) + ">>", named[i]);
    portus::HeaderList headers{{"Content-Type", reply.at("type").as_string()}};
    for (const auto& [name, value] : reply.at("headers").members()) {
        if (portus::to_lower(name) == "content-type") headers.front().second = value.as_string();
        else headers.emplace_back(name, value.is_string() ? value.as_string() : value.dump());
    }
    return {static_cast<int>(reply.at("status").as_number(504)), std::move(text), std::move(headers)};
}
}
