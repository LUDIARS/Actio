// Domain: planning-support
#pragma once
// Concordia's delegations without a connection: one per requestKey, moved on by the test.
#include <map>
#include "actio/delegation.hpp"
#include "fakes.hpp"

namespace fakes {
class Delegations final : public actio::DelegationDesk {
public:
    using Kind = actio::DelegationError::Kind;
    struct Watch { std::string id; std::function<void()> moved, ended; };
    std::optional<Kind> fails;  // The next submits
    bool loses = false;         // Takes the next submits and loses the answers
    std::map<std::string, Json> held;  // By requestKey
    std::map<std::string, Json> asked;
    std::vector<Watch> watches;
    std::size_t reads = 0;
    std::shared_ptr<Pool> pool;  // No connection may be held during a request

    Json& of(const std::string& execution) { return held.at("terpsichore:" + execution); }
    void move(const std::string& execution, const char* state, bool final, const char* reason = nullptr) {
        auto& one = of(execution);
        one.set("state", state);
        one.set("final", final);
        one.set("reason", reason ? Json(reason) : Json());
    }

    Json submit(const Json& request) override {
        require(!pool || pool->open == 0, "a database connection was held during a request");
        if (fails) throw actio::DelegationError(*fails, "断りの理由");
        const auto key = request.at("requestKey").as_string();
        const auto known = asked.find(key);
        require(known == asked.end() || known->second == request, "a request sent again differs");
        if (known == asked.end()) {
            asked.emplace(key, request);
            held.emplace(key, Json::object({{"id", "d" + std::to_string(held.size() + 1)}, {"state", "awaiting-approval"}, {"final", false}, {"reason", nullptr}}));
        }
        if (loses) throw actio::DelegationError(Kind::Unsettled, "答えがありません");
        return held.at(key);
    }
    std::vector<Json> read(const std::vector<std::string>& ids) override {
        ++reads;
        require(!pool || pool->open == 0, "a database connection was held during a request");
        require(!ids.empty() && ids.size() <= 50, "too many ids in one read");
        std::vector<Json> found;
        for (const auto& [key, one] : held) if (std::ranges::find(ids, one.at("id").as_string()) != ids.end()) found.push_back(one);
        return found;
    }
    void watch(const std::string& id, std::function<void()> moved, std::function<void()> ended) override {
        watches.push_back({id, std::move(moved), std::move(ended)});
    }
};
}
