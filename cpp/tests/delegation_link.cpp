// Domain: service-link
// Actio's requests to Concordia over a connection. Concordia is played here with the numbers of its contract.
#include <atomic>
#include <celeritas/chain_service.hpp>
#include <celeritas/node.hpp>
#include <cstdio>
#include <optional>
#include <set>
#include "actio/app.hpp"
#include "actio/service_link.hpp"
#include "service_peers.hpp"

namespace {
using namespace service_peers;
using actio::DelegationError;

class Concordia {
public:
    Concordia(const Key& actio, const std::string& localName) {
        celeritas::ChainEntrance watch;
        watch.declaration = {.operation = 0x0c02, .root_name = "delegation-watch", .timeout_ms = 86'400'000, .read_only = true};
        watch.errors = errors;
        watch.begin = [this](const portus::ChainKey& key, const celeritas::Request& request) {
            require(request.params.at("id") == "d1", "another delegation is watched");
            const auto& ctx = request.params.at("ctx");
            require(key.service == "actio" && !key.chain.empty() && key.call == "1"
                && ctx.at("chain") == Json(key.chain) && ctx.at("call") == Json(key.call), "watch identity differs");
            std::printf("delegation.watch id=d1 chain=%s call=%s\n", key.chain.c_str(), key.call.c_str());
            chains.advance(key, [&](portus::ChainTree& tree, std::int64_t now) { (void)tree.start(key.call, now); });
            const std::lock_guard lock(mutex_);
            require(watches_.empty() || watches_.back().chain != key.chain, "a new watch reused a chain");
            watches_.push_back(key);
        };
        celeritas::NodeOptions options;
        options.service = "concordia";
        options.local_name = localName;
        options.identity = key.identity;
        options.peer_check = [known = actio.fingerprint](const celeritas::PeerKey& peer) {
            return peer.sha256 == known ? std::optional<std::string>("actio") : std::nullopt;
        };
        options.verify = [this](const celeritas::Credentials& call) -> std::optional<celeritas::Caller> {
            const std::lock_guard lock(mutex_);
            // Every credential works once it was seen, until the test withdraws it.
            if (!call.subject_auth.empty() || !call.service_auth.starts_with("for-concordia-") || withdrawn_.contains(call.service_auth)) {
                ++rejected;
                return std::nullopt;
            }
            seen_ = call.service_auth;
            return celeritas::Caller{.service = call.connected_service};
        };
        options.operations = chains.operations({std::move(watch)});
        const auto once = [&](std::uint16_t number, std::function<void(const Json&, const celeritas::Reply&)> serve) {
            options.operations.push_back({.number = number, .contract_versions = {1}, .errors = errors,
                .handle = [serve = std::move(serve)](celeritas::Request&& request, const celeritas::Reply& reply) { serve(request.params, reply); }});
        };
        once(0x0c01, [this](const Json& params, const celeritas::Reply& reply) {
            const std::lock_guard lock(mutex_);
            submitted = params;
            if (refuses) return void(reply.refuse({.code = *refuses, .retryable = false, .message = "not for people"}));
            reply.finish(cbor(answer));
        });
        once(0x0c03, [this](const Json& params, const celeritas::Reply& reply) {
            require(params == Json::object({{"ids", Json::array({Json("d1"), Json("d2")})}}), "other ids are read");
            const std::lock_guard lock(mutex_);
            if (readAnswer) return void(reply.finish(cbor(*readAnswer)));
            reply.finish(cbor(Json::object({{"delegations", Json::array({answer.at("delegation")})}, {"missing", Json::array({Json("d2")})}})));
        });
        auto started = celeritas::Node::start(std::move(options));
        require(started.node != nullptr, "the test's Concordia did not start: " + started.detail);
        node_ = std::move(started.node);
    }
    ~Concordia() {
        node_->stop();
        chains.stop();
    }

    void withdraw() {
        const std::lock_guard lock(mutex_);
        withdrawn_.insert(seen_);
    }
    std::size_t watches() {
        const std::lock_guard lock(mutex_);
        return watches_.size();
    }
    // One more unit for a delegation that moved on without ending.
    void change() {
        const auto key = lastWatch();
        chains.advance(key, [&](portus::ChainTree& tree, std::int64_t now) {
            const auto added = tree.add(key.call, {.name = "changed", .key = "running", .required = false, .start = true}, now);
            if (added.change != portus::ChainChange::ok) return;
            (void)tree.set_result(added.unit, delegation());
            (void)tree.finish(added.unit, now);
        });
    }
    void finish() {
        const auto key = lastWatch();
        chains.advance(key, [&](portus::ChainTree& tree, std::int64_t now) {
            (void)tree.set_data(Json::object({{"delegation", answer.at("delegation")}}), now);
            (void)tree.finish(key.call, now);
        });
    }
    void set(std::optional<std::uint16_t> refusal, Json next) {
        const std::lock_guard lock(mutex_);
        refuses = refusal;
        answer = std::move(next);
    }

    void setRead(std::optional<Json> next) {
        const std::lock_guard lock(mutex_);
        readAnswer = std::move(next);
    }

    static Json delegation() {
        return Json::object({{"delegation", Json::object({{"id", "d1"}, {"state", "awaiting-approval"}, {"final", false},
                                                          {"reason", nullptr}, {"requestKey", "terpsichore:e"}})}, {"created", true}});
    }

    static constexpr celeritas::ContractErrors errors{.version_unsupported = 0x0c01, .unauthenticated = 0x0c02, .busy = 0x0c05, .unavailable = 0x0c06};
    const Key key;
    bool received(const Json& request) {
        const std::lock_guard lock(mutex_);
        return cbor(submitted) == cbor(request);
    }
    std::atomic<int> rejected = 0;

private:
    portus::ChainKey lastWatch() {
        const std::lock_guard lock(mutex_);
        return watches_.back();
    }

    Json submitted;
    std::mutex mutex_;
    std::vector<portus::ChainKey> watches_;
    std::set<std::string> withdrawn_;
    std::string seen_;
    std::optional<std::uint16_t> refuses;
    std::optional<Json> readAnswer;
    Json answer = delegation();
    celeritas::ChainService chains{celeritas::ChainServiceOptions{}};
    std::unique_ptr<celeritas::Node> node_;
};

std::string failure(const std::function<void()>& ask) {
    try {
        ask();
    } catch (const DelegationError& error) {
        return std::string(error.kind == DelegationError::Kind::Refused ? "refused: " : "unsettled: ") + error.what();
    }
    return "none";
}

void checkDelegations() {
    const Key own;
    const auto run = portus::uuidv4();
    Cernere cernere(own, "cernere-" + run);
    Concordia concordia(own, "concordia-" + run);
    const auto app = actio::assembleApp("test", actio::makeServices(true, {}));
    actio::ServiceLinkConfig config;
    config.privateKey = own.privatePem;
    config.cernereKeys = {cernere.key.fingerprint};
    config.clientId = "client";
    config.clientSecret = "secret";
    config.localName = "actio-" + run;
    config.cernereLocalName = cernere.localName;
    config.concordiaLocalName = "concordia-" + run;
    {
        const actio::ServiceLink without(config, app.options, app.services->setting);
        require(!without.delegations(), "delegations moved without their setting");
    }
    config.concordiaUrl = "";
    actio::ServiceLink link(config, app.options, app.services->setting);
    const auto desk = link.delegations();
    // Transport fixture only. Concordia would reject this oversized body at the application boundary.
    const std::string prompt(100'000, 'p');
    auto request = Json::object({{"requestKey", "terpsichore:split"}, {"project", "At"}, {"title", "test"}, {"body", prompt}});
    auto split = Concordia::delegation();
    auto splitRow = split.at("delegation");
    splitRow.set("requestKey", "terpsichore:split");
    split.set("delegation", splitRow);
    concordia.set(std::nullopt, split);
    const auto submit = [&] { return desk->submit(request); };

    require(failure(submit).starts_with("unsettled: "), "a request went to a service that Cernere does not name");
    cernere.offer("concordia", concordia.key.fingerprint);
    require(eventually([&] { return failure(submit) == "none"; }), "Concordia cannot be reached");
    require(concordia.received(request), "split request differs");
    request.set("requestKey", "terpsichore:e");
    request.set("body", "synthetic task");
    concordia.set(std::nullopt, Concordia::delegation());
    const auto accepted = submit();
    require(concordia.received(request) && accepted.at("id") == "d1", "the request or the answer differs");
    auto replay = Concordia::delegation();
    replay.set("created", false);
    concordia.set(std::nullopt, replay);
    require(submit() == accepted, "a replay changed the delegation");
    std::printf("delegation.submit and replay: %s\n", accepted.dump().c_str());
    const auto found = desk->read({"d1", "d2"});
    require(found.size() == 1 && found.front().at("state") == "awaiting-approval", "the reading differs");

    std::printf("delegation.read: %s\n", found.front().dump().c_str());
    const auto read = [&] { return desk->read({"d1", "d2"}); };
    const auto rejected = [&](const char* name, const std::string& result, std::string_view prefix) {
        std::printf("%s: %s\n", name, result.c_str());
        require(result.starts_with(prefix), name);
    };
    rejected("duplicate request", failure([&] { desk->read({"d1", "d1"}); }), "refused: ");
    rejected("empty request", failure([&] { desk->read({}); }), "refused: ");
    concordia.set(std::nullopt, split);
    rejected("wrong requestKey", failure(submit), "unsettled: ");
    auto missingCreated = Json::object({{"delegation", accepted}});
    concordia.set(std::nullopt, missingCreated);
    rejected("missing created", failure(submit), "unsettled: ");
    concordia.set(std::nullopt, replay);
    auto other = accepted;
    other.set("id", "d2");
    const auto wrong = [&](const char* name, Json rows, Json missing) {
        concordia.setRead(Json::object({{"delegations", rows}, {"missing", missing}}));
        rejected(name, failure(read), "unsettled: ");
    };
    wrong("non-array", Json::object(), Json::array({Json("d1"), Json("d2")}));
    wrong("unrequested", Json::array({accepted}), Json::array({Json("d3")}));
    auto unknown = accepted;
    unknown.set("id", "other");
    wrong("unrequested row", Json::array({unknown}), Json::array({Json("d2")}));
    wrong("duplicate", Json::array({accepted, accepted}), Json::array({Json("d2")}));
    wrong("overlap", Json::array({accepted, other}), Json::array({Json("d1")}));
    wrong("omission", Json::array({accepted}), Json::array());
    wrong("reordered", Json::array({other, accepted}), Json::array());
    concordia.setRead(std::nullopt);

    // A credential that Concordia rejects is replaced once, unseen.
    concordia.withdraw();
    const auto before = concordia.rejected.load();
    require(failure(submit) == "none" && concordia.rejected == before + 1, "a withdrawn credential was not replaced");

    for (const auto& [code, text] : {std::pair<std::uint16_t, std::string>{0x0c07, "refused: このプロジェクトは Concordia に登録されていません"},
             {0x0c03, "refused: Concordia が Actio からの委託を認めていません"}, {0x0c04, "refused: Concordia が委託の形"},
             {0x0c05, "unsettled: "}, {0x0c06, "unsettled: "}, {0x0c08, "unsettled: "}}) {
        concordia.set(code, Concordia::delegation());
        const auto told = failure(submit);
        std::printf("submit 0x%04x: %s\n", unsigned(code), told.c_str());
        require(told.starts_with(text) && !told.contains("not for people"), "a refusal reads differently: " + told);
    }
    concordia.set(std::nullopt, Json::object({{"delegation", Json::object({{"id", "d1"}})}}));
    require(failure(submit).starts_with("unsettled: "), "an answer of another shape was taken");
    concordia.set(std::nullopt, Concordia::delegation());

    std::atomic<int> moved = 0, ended = 0;
    desk->watch("d1", [&] { ++moved; }, [&] { ++ended; });
    require(eventually([&] { return concordia.watches() == 1 && moved > 0; }) && ended == 0, "the watch did not start");
    for (int change = 0; change < 5; ++change) {
        const int early = moved;
        concordia.change();
        require(eventually([&] { return moved > early; }) && ended == 0, "a change was not heard");
    }
    const int early = moved;
    concordia.finish();
    require(eventually([&] { return ended == 1; }) && moved > early, "the end was not heard");

    std::printf("watch updates=%d ended=%d\n", moved.load(), ended.load());
    desk->watch("d1", [] {}, [&] { ++ended; });
    require(eventually([&] { return concordia.watches() == 2; }), "a second watch did not start");
    link.stop();
    require(ended == 1 && failure(submit).starts_with("unsettled: "), "a stopped link still answers");
    desk->watch("d1", [&] { ++ended; }, [&] { ++ended; });
    require(ended == 1, "a stopped link still watches");
}
}

int main() try {
    checkDelegations();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
