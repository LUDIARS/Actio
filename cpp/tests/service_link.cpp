// Domain: service-link
// The entrance for other services: how params become the HTTP request that does the work, who comes in, and that it stays
// shut without its settings. Cernere is played here, and every key is made for one run.
#include "actio/service_link.hpp"
#include <algorithm>
#include <celeritas/node.hpp>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <map>
#include <mutex>
#include <openssl/pem.h>
#include <set>
#include <stdexcept>
#include <thread>
#include <utility>
#include "actio/app.hpp"
#include "desk.hpp"
#include "paseto_signer.hpp"
#include "portus/cbor.hpp"
#include "portus/id.hpp"
#include "portus/service_session.hpp"
#include "portus/tls_mutual.hpp"
#include "portus/util.hpp"

namespace {
using namespace std::chrono_literals;
using portus::Json;
using actio::wire::Failure;

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

std::string cbor(const Json& value) { return portus::cbor_encode(value).bytes.value(); }
Json decoded(const std::string& bytes) { return portus::cbor_decode(bytes).value.value(); }
const actio::wire::Operation& operation(std::string_view name) {
    return *std::ranges::find(actio::wire::operations(), name, &actio::wire::Operation::name);
}

// ── params → HTTP request ────────────────────────────────────────

// Every route repeats what it was asked, or fails with `status`.
portus::HttpServerOptions echoing(int& status) {
    portus::HttpServerOptions options;
    for (const auto& each : actio::wire::operations())
        options.routes.emplace_back(std::string(each.method), std::string(each.path), [&status](portus::RequestContext& request) {
            if (status >= 400) return portus::json(Json::object({{"error", "why"}, {"detail", "not for others"}}), status);
            return portus::json(Json::object({{"method", request.method}, {"target", request.target}, {"query", request.query},
                                              {"id", request.params.at("id")}, {"body", request.body}, {"half", 1.5}}), status);
        });
    options.middlewares.push_back([](portus::RequestContext& request, const portus::Next& next) {
        const auto expected = request.path.starts_with("/api/chat/") ? "Bearer shared" : "";
        require(request.remote_addr == "127.0.0.1" && request.headers.get("authorization") == expected, "the credential differs");
        return next();
    });
    return options;
}

void checkDesk() {
    int status = 200;
    const auto options = echoing(status);
    const actio::wire::Desk desk(options, [](const std::string& key) {
        return std::string(key == "ACTIO_CHAT_SHARED_SECRET" ? "shared" : "");
    });
    const auto ask = [&](std::string_view name, const Json& params) { return desk.answer(operation(name), params); };
    const auto refused = [&](std::string_view name, const Json& params) {
        const auto answer = ask(name, params);
        require(answer.refused.has_value(), "an unusable request went through");
        return *answer.refused;
    };

    const auto listed = decoded(ask("task.list", Json::object({{"q", "a&b=c"}, {"limit", 5}})).body);
    require(listed.at("target") == "/api/tasks?q=a%26b%3Dc&limit=5" && listed.at("query").at("q") == "a&b=c"
        && listed.at("query").at("limit") == "5", "query differs");
    require(listed.at("half") == "1.5", "a fraction did not become text");
    const auto read = decoded(ask("task.read", Json::object({{"id", "categories/../x"}})).body);
    require(read.at("id") == "categories/../x" && read.at("target") == "/api/tasks/categories%2F..%2Fx", "path differs");
    const auto updated = decoded(ask("task.update", Json::object({{"id", "t"}, {"changes", Json::object({{"title", "new"}})}})).body);
    require(updated.at("method") == "PATCH" && updated.at("body") == R"({"title":"new"})", "changes differ");
    const auto admitted = decoded(ask("chat.command.admit", Json::object({{"guildId", "g"}, {"channelId", "c"}})).body);
    require(admitted.at("body") == R"({"guildId":"g","channelId":"c"})", "fields differ");

    for (const auto& [params, why] : {std::pair{Json::object(), "id is required"},
                                      std::pair{Json::object({{"id", ""}}), "id must be a string that is not empty"},
                                      std::pair{Json::object({{"id", 1}}), "id must be a string that is not empty"},
                                      std::pair{Json::object({{"id", "t"}, {"more", 1}}), "unknown key: more"}}) {
        const auto refusal = refused("task.read", params);
        require(refusal.code == Failure::InvalidArgument && refusal.message == why, "refused for another reason: " + refusal.message);
    }
    require(refused("task.create", Json::object({{"task", "text"}})).code == Failure::InvalidArgument
        && refused("task.list", Json::object({{"q", Json::array()}})).code == Failure::InvalidArgument, "a wrong type went through");

    const auto create = [&] { return ask("task.create", Json::object({{"task", Json::object({{"title", "t"}})}})); };
    require(decoded(create().body).at("created") == Json(false), "a found task counts as created");
    status = 201;
    require(decoded(create().body).at("created") == Json(true), "a new task does not count as created");
    for (const auto& [code, failure, retryable] : {std::tuple{400, Failure::InvalidArgument, false}, std::tuple{401, Failure::Forbidden, false},
                                                   std::tuple{403, Failure::Forbidden, false}, std::tuple{404, Failure::NotFound, false},
                                                   std::tuple{409, Failure::Conflict, false}, std::tuple{413, Failure::TooLarge, false},
                                                   std::tuple{500, Failure::Unavailable, false}, std::tuple{503, Failure::Unavailable, true}}) {
        status = code;
        const auto refusal = refused("team.list", Json::object());
        require(refusal.code == failure && refusal.retryable == retryable, "status " + std::to_string(code) + " maps elsewhere");
        require(refusal.message == (code == 500 ? "internal error" : "why"), "the words of the refusal differ");
    }
}

void checkTable() {
    std::set<std::uint16_t> numbers;
    for (const auto& each : actio::wire::operations())
        require(numbers.insert(each.number).second && each.number >> 8 == 0x0b && each.scope.contains(':'), "the table is broken");
    bool missing = false;
    try {
        const actio::wire::Desk desk(portus::HttpServerOptions{}, {});
    } catch (const std::logic_error&) {
        missing = true;
    }
    require(missing, "an operation without a route was taken");
}

// ── settings ─────────────────────────────────────────────────────

void checkConfig() {
    using Settings = std::map<std::string, std::string>;
    const auto read = [](const Settings& settings) {
        return actio::readServiceLinkConfig([&](const std::string& key) {
            const auto found = settings.find(key);
            return found == settings.end() ? std::string() : found->second;
        });
    };
    const Settings whole{{"ACTIO_SERVICE_LINK_KEY", "first\\nsecond"}, {"ACTIO_SERVICE_LINK_CERNERE_KEY", std::string(64, 'a')},
                         {"CERNERE_PROJECT_CLIENT_ID", "id"}, {"CERNERE_PROJECT_CLIENT_SECRET", "hidden"}};
    require(read(whole)->privateKey == "first\nsecond" && read(whole)->cernereUrl.empty(), "settings differ");
    auto keyless = whole;
    keyless.erase("ACTIO_SERVICE_LINK_KEY");
    require(!read(keyless) && !read({}), "it would open without a key");
    const auto refused = [&](const std::string& key, const std::string& value) {
        auto settings = whole;
        settings[key] = value;
        try {
            read(settings);
        } catch (const std::invalid_argument& error) {
            const std::string text = error.what();
            require(text.contains(key) && !text.contains("hidden") && !text.contains("second"), "the reason is wrong: " + text);
            return true;
        }
        return false;
    };
    require(refused("ACTIO_SERVICE_LINK_CERNERE_KEY", "") && refused("ACTIO_SERVICE_LINK_CERNERE_KEY", std::string(64, 'A'))
        && refused("ACTIO_SERVICE_LINK_CERNERE_URL", "https://cernere.example.test") && refused("CERNERE_PROJECT_CLIENT_ID", "")
        && refused("CERNERE_PROJECT_CLIENT_SECRET", " "), "a broken setting was taken");
}

// ── over a connection ────────────────────────────────────────────

struct Key {
    Key() {
        const std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(EVP_PKEY_Q_keygen(nullptr, nullptr, "ED25519"), EVP_PKEY_free);
        const std::unique_ptr<BIO, decltype(&BIO_free_all)> out(BIO_new(BIO_s_mem()), BIO_free_all);
        require(key && out && PEM_write_bio_PrivateKey(out.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr) == 1, "no key for the test");
        privatePem.resize(static_cast<std::size_t>(BIO_pending(out.get())));
        require(BIO_read(out.get(), privatePem.data(), static_cast<int>(privatePem.size())) > 0, "no key for the test");
        identity = {.certificate_pem = portus::tls_self_signed(privatePem), .private_key_pem = privatePem};
        fingerprint = celeritas::public_key_sha256(identity.certificate_pem).value();
    }
    std::string privatePem, fingerprint;
    celeritas::Identity identity;
};

// What Cernere's register says about the callers. A change reaches Actio at once.
class Cernere {
public:
    Cernere(const Key& actio, std::string name) : localName(std::move(name)) {
        celeritas::NodeOptions options;
        options.service = "cernere";
        options.local_name = localName;
        options.identity = key.identity;
        options.peer_check = [known = actio.fingerprint](const celeritas::PeerKey& peer) {
            return peer.sha256 == known ? std::optional<std::string>("actio") : std::nullopt;
        };
        options.verify = [](const celeritas::Credentials& call) -> std::optional<celeritas::Caller> {
            const bool opening = call.operation == std::to_underlying(portus::ServiceLinkOperation::open_session);
            if (call.service_auth != (opening ? "client:secret" : "session-token")) return std::nullopt;
            return celeritas::Caller{.service = call.connected_service};
        };
        const auto serve = [&](portus::ServiceLinkOperation number, std::function<Json(const Json&)> answer) {
            options.operations.push_back({.number = std::to_underlying(number), .contract_versions = {portus::kServiceLinkVersion},
                .errors = {.version_unsupported = 0x0501, .unauthenticated = 0x0502, .busy = 0x0506, .unavailable = 0x0507},
                .handle = [answer = std::move(answer)](celeritas::Request&& request, const celeritas::Reply& reply) {
                    reply.finish(cbor(answer(request.params)));
                }});
        };
        serve(portus::ServiceLinkOperation::open_session, [this](const Json&) {
            const std::lock_guard lock(mutex_);
            return Json::object({{"session", "s"}, {"token", "session-token"}, {"expiresInMs", 900'000}, {"register", current()}});
        });
        serve(portus::ServiceLinkOperation::wait_register, [this](const Json& params) {
            std::unique_lock lock(mutex_);
            changed_.wait_for(lock, 200ms, [&] { return params.at("revision") != Json(std::to_string(revision_)); });
            return params.at("revision") == Json(std::to_string(revision_)) ? Json::object() : Json::object({{"register", current()}});
        });
        auto started = celeritas::Node::start(std::move(options));
        require(started.node != nullptr, "the test's Cernere did not start: " + started.detail);
        node_ = std::move(started.node);
    }

    void admit(const std::string& service, const std::string& fingerprint, std::vector<std::string> scopes) {
        change([&] { peers_[service] = {fingerprint, std::move(scopes)}; });
    }
    void remove(const std::string& service) {
        change([&] { peers_.erase(service); });
    }

    Json claims(const std::string& service, const std::string& fingerprint) const {
        const auto now = portus::now_ms();
        return Json::object({{"kind", "service"}, {"sub", service}, {"aud", "actio"}, {"scope", Json::array()}, {"gen", 1},
                             {"cnf", Json::object({{"spki", fingerprint}})}, {"iat", portus::iso_time(now)},
                             {"exp", portus::iso_time(now + 900'000)}, {"jti", portus::uuidv4()}});
    }

    const Key key;
    const paseto_test::Signer signer;
    const std::string localName;

private:
    struct Peer { std::string fingerprint; std::vector<std::string> scopes; };

    template<class Change>
    void change(const Change& apply) {
        const std::lock_guard lock(mutex_);
        apply();
        ++revision_;
        changed_.notify_all();
    }
    Json current() const {
        auto peers = Json::array();
        for (const auto& [service, peer] : peers_) {
            auto scopes = Json::array();
            for (const auto& scope : peer.scopes) scopes.push_back(scope);
            peers.push_back(Json::object({{"service", service}, {"keys", Json::array({Json(peer.fingerprint)})}, {"generation", 1},
                                          {"inbound", true}, {"outbound", false}, {"scopes", std::move(scopes)}}));
        }
        return Json::object({{"revision", std::to_string(revision_)}, {"peers", std::move(peers)},
                             {"signingKeys", Json::array({Json::object({{"kid", "k"}, {"publicKey", portus::base64_encode(signer.publicKey())}})})}});
    }

    std::mutex mutex_;
    std::condition_variable changed_;
    std::map<std::string, Peer> peers_;
    int revision_ = 1;
    std::unique_ptr<celeritas::Node> node_;
};

struct Service {
    Service(std::string name, const Key& actio, const std::string& actioName) : name(std::move(name)) {
        celeritas::NodeOptions options;
        options.service = this->name;
        options.identity = key.identity;
        options.local = false;
        options.peer_check = [known = actio.fingerprint](const celeritas::PeerKey& peer) {
            return peer.sha256 == known ? std::optional<std::string>("actio") : std::nullopt;
        };
        auto started = celeritas::Node::start(std::move(options));
        require(started.node != nullptr, "the test's service did not start: " + started.detail);
        node = std::move(started.node);
        peer.emplace(node->peer({.service = "actio", .local_name = actioName}));
    }

    celeritas::Answer ask(std::string_view operationName, const Json& params, const std::string& auth, const std::string& subject = {},
                          std::uint16_t version = actio::wire::contractVersion) const {
        return peer->call({.operation = operation(operationName).number, .contract_version = version, .service_auth = auth,
                           .subject_auth = subject, .params = cbor(params)}, 30s);
    }

    const std::string name;
    const Key key;
    std::unique_ptr<celeritas::Node> node;
    std::optional<celeritas::Peer> peer;
};

struct TaskPool final : portus::DbPool {
    struct Connection final : portus::DbConnection {
        void begin(portus::DbDeadline) override {}
        void commit(portus::DbDeadline) override {}
        void rollback(portus::DbDeadline) override {}
        void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult& result) override {
            if (query.sql.contains("FROM tasks WHERE id = $1")) {
                if (query.params.at(0) == "task-a") result.append({R"({"id":"task-a","ownerId":"actio-local","title":"題名","slackDays":null})"});
            } else if (query.sql.contains(" ORDER BY updated_at DESC, id DESC LIMIT ")) {
                result.append({R"({"id":"task-a","pluginPayload":{"ratio":0.25}})", "task-a", "1760000000000", "1750000000000", std::nullopt, "0"});
            }
        }
    };
    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override { return std::make_unique<Connection>(); }
};

actio::App realApp() {
    auto services = actio::makeServices(true, std::make_shared<TaskPool>());
    services->setting = [](const std::string&) { return std::string(); };
    return actio::assembleApp("test", services);
}

template<class Condition>
bool eventually(const Condition& condition) {
    const auto until = std::chrono::steady_clock::now() + 60s;
    while (std::chrono::steady_clock::now() < until) {
        if (condition()) return true;
        std::this_thread::sleep_for(20ms);
    }
    return false;
}

std::string outcome(const celeritas::Answer& answer) {
    if (answer.body) return "ok";
    if (answer.refused) return "refused " + std::to_string(answer.refused->code & 0xff) + (answer.refused->retryable ? " retryable" : "");
    return "lost";
}

std::string refusal(Failure failure) { return "refused " + std::to_string(std::to_underlying(failure) & 0xff); }

void checkConnection() {
    const Key own;
    const auto run = portus::uuidv4();
    Cernere cernere(own, "cernere-" + run);
    const Service concordia("concordia", own, "actio-" + run);
    const Service stranger("stranger", own, "actio-" + run);
    const auto app = realApp();
    actio::ServiceLinkConfig config;
    config.privateKey = own.privatePem;
    config.cernereKey = cernere.key.fingerprint;
    config.clientId = "client";
    config.clientSecret = "secret";
    config.localName = "actio-" + run;
    config.cernereLocalName = cernere.localName;
    actio::ServiceLink link(config, app.options, app.services->setting);

    const auto token = [&](const Service& service) { return cernere.signer.sign(cernere.claims(service.name, service.key.fingerprint)); };
    const auto auth = token(concordia);
    // Nobody is in the register yet.
    require(outcome(concordia.ask("team.list", Json::object(), auth)) == "lost", "an unregistered service came in");
    cernere.admit("concordia", concordia.key.fingerprint, {"actio-task:read", "actio-team:read"});
    require(eventually([&] { return outcome(concordia.ask("team.list", Json::object(), auth)) == "ok"; }), "a registered service stays out");

    // The answer of the HTTP address.
    const auto page = concordia.ask("task.list", Json::object({{"limit", 1}}), auth);
    require(page.body && page.body->at("tasks").items().at(0).at("id") == "task-a"
        && page.body->at("tasks").items().at(0).at("pluginPayload").at("ratio") == "0.25", "the page differs");
    const auto task = concordia.ask("task.read", Json::object({{"id", "task-a"}}), auth);
    require(task.body && task.body->at("task").at("title") == "題名", "the task differs");
    require(concordia.ask("auth.me", Json::object(), auth).body.value().at("id") == "actio-local", "it acts as somebody else");

    const auto answered = [&](std::string_view name, const Json& params) { return outcome(concordia.ask(name, params, auth)); };
    require(answered("task.read", Json::object({{"id", "none"}})) == refusal(Failure::NotFound), "a missing task was found");
    require(answered("task.list", Json::object({{"limit", 0}})) == refusal(Failure::InvalidArgument), "a wrong limit was taken");
    require(answered("task.delete", Json::object({{"id", "task-a"}})) == refusal(Failure::Forbidden), "a reader deletes");
    require(answered("chat.command.admit", Json::object()) == refusal(Failure::Forbidden), "the scope is looked at too late");
    require(outcome(concordia.ask("team.list", Json::object(), auth, "a-user")) == refusal(Failure::Unauthenticated), "a user's proof was taken");
    require(outcome(concordia.ask("team.list", Json::object(), auth, {}, 2)) == refusal(Failure::VersionUnsupported), "another version was taken");

    for (const auto& [name, value] : {std::pair<const char*, Json>{"aud", "memoria"}, {"sub", "memoria"}, {"gen", 0}, {"kind", "user_for_project"},
                                      {"exp", "2026-01-01T00:00:00.000Z"}, {"cnf", Json::object({{"spki", stranger.key.fingerprint}})}}) {
        auto claims = cernere.claims("concordia", concordia.key.fingerprint);
        claims.set(name, value);
        require(outcome(concordia.ask("team.list", Json::object(), cernere.signer.sign(claims))) == refusal(Failure::Unauthenticated),
                std::string("a wrong claim was taken: ") + name);
    }
    require(outcome(stranger.ask("team.list", Json::object(), token(stranger))) == "lost", "an unknown key came in");

    cernere.remove("concordia");
    require(eventually([&] { return outcome(concordia.ask("team.list", Json::object(), auth)) == "lost"; }), "a removed service stays");
    link.stop();
    link.stop();

    config.privateKey = "not a key";
    try {
        const actio::ServiceLink broken(config, app.options, app.services->setting);
        throw std::runtime_error("it opened with a broken key");
    } catch (const std::invalid_argument& error) {
        require(std::string(error.what()).contains("ACTIO_SERVICE_LINK_KEY"), "the reason is wrong");
    }
}
}

int main() try {
    checkTable();
    checkDesk();
    checkConfig();
    checkConnection();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
