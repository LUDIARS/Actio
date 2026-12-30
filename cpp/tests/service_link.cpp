// Domain: service-link
// The entrance for other services: how params become the HTTP request that does the work, who comes in, and that it stays
// shut without its settings. Cernere is played here, and every key is made for one run.
#include "actio/service_link.hpp"
#include <atomic>
#ifdef __linux__
#include <cstdlib>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#include "portus/tcp_conn.hpp"
#include "portus/service_frame.hpp"
static_assert(portus::kServiceAlpn == "ludiars-service/4");
#endif
#include <algorithm>
#include <celeritas/node.hpp>
#include <chrono>
#include <cstdio>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>
#include "actio/app.hpp"
#include "desk.hpp"
#include "portus/cbor.hpp"
#include "portus/id.hpp"
#include "portus/util.hpp"
#include "service_peers.hpp"

namespace {
using namespace std::chrono_literals;
using portus::Json;
using actio::wire::Failure;

using namespace service_peers;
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
    const Settings whole{{"ACTIO_SERVICE_LINK_KEY", "first\nsecond"}, {"ACTIO_SERVICE_LINK_CERNERE_KEYS", std::string(64, 'a')},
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
    require(refused("ACTIO_SERVICE_LINK_CERNERE_KEYS", "") && refused("ACTIO_SERVICE_LINK_CERNERE_KEYS", std::string(64, 'A'))
        && refused("ACTIO_SERVICE_LINK_CERNERE_URL", "https://cernere.example.test") && refused("CERNERE_PROJECT_CLIENT_ID", "")
        && refused("CERNERE_PROJECT_CLIENT_SECRET", " ") && refused("ACTIO_SERVICE_LINK_CONCORDIA", "1")
        && refused("ACTIO_SERVICE_LINK_CONCORDIA", "https://concordia.example.test"), "a broken setting was taken");
    for (const auto* key : {"ACTIO_SERVICE_LINK_CERNERE_URL", "ACTIO_SERVICE_LINK_CONCORDIA"}) {
        for (const auto* invalid : {"wss://", "wss://:443", "wss://example.test:65536", "wss://example.test:",
                                    "wss://hidden@example.test", "wss://@example.test", "wss://example.test/#hidden"}) {
            require(refused(key, invalid), "invalid WSS destination accepted");
        }
        std::printf("%s: invalid WSS destinations refused\n", key);
    }
    auto remote = whole;
    remote["ACTIO_SERVICE_LINK_CERNERE_URL"] = "wss://[::1]:8443/register";
    remote["ACTIO_SERVICE_LINK_CONCORDIA"] = "wss://concordia.example.test:443/service";
    require(read(remote)->cernereUrl == remote.at("ACTIO_SERVICE_LINK_CERNERE_URL")
            && read(remote)->concordiaUrl == remote.at("ACTIO_SERVICE_LINK_CONCORDIA"), "valid WSS destination changed");
    const std::string first(64, 'a'), second(64, 'b'), older(64, 'c');
    require(refused("ACTIO_SERVICE_LINK_CERNERE_KEYS", first + ',') && refused("ACTIO_SERVICE_LINK_CERNERE_KEYS", first + second)
        && refused("ACTIO_SERVICE_LINK_CERNERE_KEYS", first + ',' + second + ',' + older), "broken fingerprints were taken");
    using Keys = std::vector<std::string>;
    auto changing = whole;
    require(read(changing)->cernereKeys == Keys{first}, "one fingerprint differs");
    changing["ACTIO_SERVICE_LINK_CERNERE_KEYS"] = first + " , " + second;
    changing["ACTIO_SERVICE_LINK_CERNERE_KEY"] = older;
    require(read(changing)->cernereKeys == Keys{first, second}, "two fingerprints differ");
    changing.erase("ACTIO_SERVICE_LINK_CERNERE_KEYS");
    require(read(changing)->cernereKeys == Keys{older}, "the older name is not read");
    changing["ACTIO_SERVICE_LINK_CERNERE_KEY"] = older + ',' + first;
    require(read(changing)->cernereKeys == Keys{older, first}, "the older name does not take two");
    auto delegating = whole;
    delegating["ACTIO_SERVICE_LINK_CONCORDIA"] = "local";
    require(!read(whole)->concordiaUrl && read(delegating)->concordiaUrl == "", "the way of delegations differs");
    delegating["ACTIO_SERVICE_LINK_CONCORDIA"] = "wss://concordia.example.test";
    require(read(delegating)->concordiaUrl == "wss://concordia.example.test", "the address of Concordia differs");
}

// ── over a connection ────────────────────────────────────────────

struct Service {
    Service(std::string name, const Key& actio, const std::string& actioName, Key identity = {}) : name(std::move(name)), key(std::move(identity)) {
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
    std::atomic<bool> inserted = false;
    struct Connection final : portus::DbConnection {
        explicit Connection(std::atomic<bool>& state) : inserted(state) {}
        std::atomic<bool>& inserted;
        void begin(portus::DbDeadline) override {}
        void commit(portus::DbDeadline) override {}
        void rollback(portus::DbDeadline) override {}
        void execute(const portus::DbQuery& query, portus::DbDeadline, portus::DbResult& result) override {
            const auto row = R"({"id":"task-rwf","ownerId":"actio-local","source":"cc-rwf","sourceRef":"run-1","title":"test","status":"todo"})";
            if (query.sql.starts_with("INSERT INTO tasks (")) {
                const auto input = Json::parse(query.params.at(0).value());
                require(input.at("source") == "cc-rwf" && input.at("source_ref") == "run-1" && query.sql.contains("ON CONFLICT(source, source_ref)"),
                        "missing schedule identity");
                if (!inserted.exchange(true)) result.append({row});
            } else if (query.sql.contains("FROM tasks WHERE source = $1 AND source_ref = $2")) {
                if (inserted && query.params.at(0) == "cc-rwf" && query.params.at(1) == "run-1") result.append({row});
            } else if (query.sql.contains("FROM tasks WHERE id = $1")) {
                if (query.params.at(0) == "task-a") result.append({R"({"id":"task-a","ownerId":"actio-local","title":"題名","slackDays":null})"});
            } else if (query.sql.contains(" ORDER BY updated_at DESC, id DESC LIMIT ")) {
                result.append({R"({"id":"task-a","pluginPayload":{"ratio":0.25}})", "task-a", "1760000000000", "1750000000000", std::nullopt, "0"});
            }
        }
    };
    std::unique_ptr<portus::DbConnection> acquire(portus::DbDeadline) override { return std::make_unique<Connection>(inserted); }
};

actio::App realApp(bool local = true) {
    auto services = actio::makeServices(local, std::make_shared<TaskPool>());
    services->setting = [](const std::string&) { return std::string(); };
    return actio::assembleApp("test", services);
}

std::string outcome(const celeritas::Answer& answer) {
    if (answer.body) return "ok";
    if (answer.refused) return "refused " + std::to_string(answer.refused->code & 0xff) + (answer.refused->retryable ? " retryable" : "");
    return "lost";
}

std::string refusal(Failure failure) { return "refused " + std::to_string(std::to_underlying(failure) & 0xff); }

#ifdef __linux__
// Use the same registered key on the same AF_UNIX listener for the old ALPN and the v4 control.
void checkOldWire(const std::string& name, const Key& client, const Key& server) {
    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    const auto folder = runtime && *runtime == '/' ? std::string(runtime) + "/celeritas" : "/tmp/celeritas-" + std::to_string(geteuid());
    const auto path = folder + "/" + name + ".sock";
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    require(path.size() < sizeof(address.sun_path), "socket path too long");
    std::copy(path.begin(), path.end(), address.sun_path);
    auto context = portus::TlsMutualContext::create(portus::TlsRole::client, {
        .certificate_chain_pem = client.identity.certificate_pem, .private_key_pem = client.privatePem,
        .alpn = "ludiars-service/3", .verify_peer = [&](const portus::TlsPeerView& peer) {
            return peer.key_sha256 == server.fingerprint ? std::optional<std::string>("actio") : std::nullopt;
        }});
    require(context.context != nullptr, "v3 client configuration failed");
    portus::TlsPeer peer;
    std::unique_ptr<SSL, decltype(&SSL_free)> tls(SSL_new(context.context->native_handle()), SSL_free);
    const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    require(tls && fd >= 0 && connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0
        && SSL_set_fd(tls.get(), fd) == 1, "v3 client did not reach the listener");
    SSL_set_app_data(tls.get(), &peer);
    ERR_clear_error();
    const int result = SSL_connect(tls.get());
    const auto reason = ERR_GET_REASON(ERR_peek_last_error());
    close(fd);
    std::printf("v3 ALPN result=%d reason=%d\n", result, reason);
    require(result < 0 && reason == SSL_R_TLSV1_ALERT_NO_APPLICATION_PROTOCOL, "expected ALPN refusal");
}

void checkProcesses() {
    const Key own, client;
    const auto run = portus::uuidv4();
    const auto name = "actio-" + run;
    int channel[2];
    require(socketpair(AF_UNIX, SOCK_SEQPACKET, 0, channel) == 0, "no credential channel");
    // Fork before starting any workers. Only the synthetic credential crosses this channel.
    const auto pid = fork();
    require(pid >= 0, "fork failed");
    if (pid == 0) {
        close(channel[0]);
        char buffer[4096];
        const auto length = recv(channel[1], buffer, sizeof buffer, MSG_TRUNC);
        close(channel[1]);
        require(length > 0 && length <= ssize_t(sizeof buffer), "test credential missing");
        const std::string auth(buffer, length);
        const Json params = Json::object({{"task", Json::object({{"title", "test"}, {"source", "cc-rwf"}, {"source_ref", "run-1"}})}});
        for (bool first : {true, false}) {
            const Service caller("concordia", own, name, client);
            require(eventually([&] { return caller.ask("task.read", Json::object({{"id", "task-a"}}), auth).body.has_value(); }),
                    "task.read over IPC failed");
            if (first) checkOldWire(name, client, own);
            const auto answer = caller.ask("task.create", params, auth);
            std::printf("IPC pid=%d task.create: %s\n", int(getpid()), answer.body ? answer.body->dump().c_str() : outcome(answer).c_str());
            require(answer.body && answer.body->at("created") == Json(first) && answer.body->at("task").at("id") == "task-rwf",
                    "task replay after reconnect differs");
        }
        return;
    }
    close(channel[1]);
    Cernere cernere(own, "cernere-" + run);
    cernere.admit("concordia", client.fingerprint, {"actio-task:read", "actio-task:write"});
    const auto app = realApp();
    actio::ServiceLinkConfig config;
    config.privateKey = own.privatePem;
    config.cernereKeys = {cernere.key.fingerprint};
    config.clientId = "client";
    config.clientSecret = "secret";
    config.localName = name;
    config.cernereLocalName = cernere.localName;
    actio::ServiceLink link(config, app.options, app.services->setting);
    const auto token = cernere.signer.sign(cernere.claims("concordia", client.fingerprint));
    require(send(channel[0], token.data(), token.size(), MSG_NOSIGNAL) == ssize_t(token.size()), "no test credential sent");
    close(channel[0]);
    int status = 0;
    require(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0, "IPC client failed");
    std::printf("IPC Actio pid=%d client=%d\n", int(getpid()), int(pid));
}
#endif

void checkConnection(bool local) {
    const Key own;
    const auto run = portus::uuidv4();
    Cernere cernere(own, "cernere-" + run);
    const Service concordia("concordia", own, "actio-" + run);
    const Service stranger("stranger", own, "actio-" + run);
    const auto app = realApp(local);
    actio::ServiceLinkConfig config;
    config.privateKey = own.privatePem;
    config.cernereKeys = {Key().fingerprint, cernere.key.fingerprint};    // Cernere has changed to the second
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
    if (!local) {
        // A service scope does not sign the caller in as the owner of a public deployment.
        require(eventually([&] {
            const auto answer = concordia.ask("task.list", Json::object(), auth);
            if (!answer.refused) return false;
            std::printf("public task.list with read scope: 0x%04x\n", unsigned(answer.refused->code));
            return answer.refused->code == std::to_underlying(Failure::Forbidden);
        }), "a service credential acted as the owner outside local mode");
        return;
    }
    require(eventually([&] { return outcome(concordia.ask("team.list", Json::object(), auth)) == "ok"; }), "a registered service stays out");

    // The answer of the HTTP address.
    const auto page = concordia.ask("task.list", Json::object({{"limit", 1}}), auth);
    require(page.body && page.body->at("tasks").items().at(0).at("id") == "task-a"
        && page.body->at("tasks").items().at(0).at("pluginPayload").at("ratio") == "0.25", "the page differs");
    const auto task = concordia.ask("task.read", Json::object({{"id", "task-a"}}), auth);
    if (task.body) std::printf("task.read: %s\n", task.body->dump().c_str());
    require(task.body && task.body->at("task").at("title") == "題名", "the task differs");
    require(concordia.ask("auth.me", Json::object(), auth).body.value().at("id") == "actio-local", "it acts as somebody else");

    const auto answered = [&](std::string_view name, const Json& params) {
        const auto result = outcome(concordia.ask(name, params, auth));
        std::printf("%s %s: %s\n", std::string(name).c_str(), params.dump().c_str(), result.c_str());
        return result;
    };
    require(answered("task.read", Json::object({{"id", "none"}})) == refusal(Failure::NotFound), "a missing task was found");
    require(answered("task.list", Json::object({{"limit", 0}})) == refusal(Failure::InvalidArgument), "a wrong limit was taken");
    require(answered("task.delete", Json::object({{"id", "task-a"}})) == refusal(Failure::Forbidden), "a reader deletes");
    require(answered("chat.command.admit", Json::object()) == refusal(Failure::Forbidden), "the scope is looked at too late");
    require(outcome(concordia.ask("team.list", Json::object(), auth, "a-user")) == refusal(Failure::Unauthenticated), "a user's proof was taken");
    require(outcome(concordia.ask("team.list", Json::object(), auth, {}, 2)) == refusal(Failure::VersionUnsupported), "another version was taken");

    for (const auto& [name, value] : {std::pair<const char*, Json>{"aud", "memoria"}, {"sub", "memoria"}, {"gen", 0}, {"kind", "user_for_project"},
                                      {"exp", portus::iso_time(portus::now_ms() - 60000)}, {"cnf", Json::object({{"spki", stranger.key.fingerprint}})}}) {
        auto claims = cernere.claims("concordia", concordia.key.fingerprint);
        claims.set(name, value);
        const auto rejected = outcome(concordia.ask("team.list", Json::object(), cernere.signer.sign(claims)));
        std::printf("invalid %s: %s\n", name, rejected.c_str());
        require(rejected == refusal(Failure::Unauthenticated),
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

int main(int argc, char** argv) try {
#ifdef __linux__
    if (argc == 2 && std::string_view(argv[1]) == "ipc") {
        checkProcesses();
        return 0;
    }
#endif
    checkTable();
    checkDesk();
    checkConfig();
    checkConnection(true);
    checkConnection(false);
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
