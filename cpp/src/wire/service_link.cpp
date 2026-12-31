// Domain: service-link
#include "actio/service_link.hpp"
#include <celeritas/node.hpp>
#include <stdexcept>
#include <utility>
#include "actio/log.hpp"
#include "concordia_desk.hpp"
#include "desk.hpp"
#include "portus/cbor.hpp"
#include "portus/service_session.hpp"
#include "portus/tls_mutual.hpp"
#include "portus/url.hpp"
#include "portus/util.hpp"

namespace actio {
namespace {
using portus::Json;
constexpr const char* cernere = "cernere";

constexpr celeritas::ContractErrors contractErrors{
    .version_unsupported = std::to_underlying(wire::Failure::VersionUnsupported),
    .unauthenticated = std::to_underlying(wire::Failure::Unauthenticated),
    .busy = std::to_underlying(wire::Failure::Busy),
    .unavailable = std::to_underlying(wire::Failure::Unavailable)};

// A vault may hold the lines of a PEM joined by a backslash and an n.
std::string readPem(std::string text) {
    for (auto at = text.find("\\n"); at != std::string::npos; at = text.find("\\n", at + 1)) text.replace(at, 2, "\n");
    return text;
}

celeritas::Identity identityFrom(const std::string& privateKey) try {
    return {.certificate_pem = portus::tls_self_signed(privateKey), .private_key_pem = privateKey};
} catch (const std::invalid_argument&) {
    throw std::invalid_argument("ACTIO_SERVICE_LINK_KEY must be an Ed25519 private key in PEM");
}

// One fingerprint, or two separated by a comma. `name` says in the refusal which setting is wrong.
std::vector<std::string> readFingerprints(const char* name, const std::string& text) {
    std::vector<std::string> keys;
    for (const auto& part : portus::split(text, ',')) {
        keys.emplace_back(portus::trim(part));
        if (keys.back().size() != 64 || keys.back().find_first_not_of("0123456789abcdef") != std::string::npos)
            throw std::invalid_argument(std::string(name) + " must be a SHA-256 in lower case hex, or two separated by a comma");
    }
    if (keys.size() > 2) throw std::invalid_argument(std::string(name) + " takes at most two keys");
    return keys;
}

// Match the transport parser at startup. Never put the address or credentials in an error.
bool remoteAddress(const std::string& address) {
    portus::Url parsed;
    if (!address.starts_with("wss://") || !portus::parse_url(address, parsed) || address.contains('#')) return false;
    const auto authority = std::string_view(address).substr(6);
    const auto host = authority.substr(0, authority.find_first_of("/?"));
    return !host.contains('@') && !host.ends_with(':');
}

void logLink(const std::string& message) { logInfo("[service-link] " + message); }
}

std::optional<ServiceLinkConfig> readServiceLinkConfig(const std::function<std::string(const std::string&)>& setting) {
    ServiceLinkConfig config;
    config.privateKey = readPem(setting("ACTIO_SERVICE_LINK_KEY"));
    if (portus::trim(config.privateKey).empty()) return std::nullopt;
    const auto required = [&](const char* name) {
        auto value = std::string(portus::trim(setting(name)));
        if (value.empty()) throw std::invalid_argument(std::string("ACTIO_SERVICE_LINK_KEY requires ") + name);
        return value;
    };
    // The singular is the older name. It counts only without the other.
    constexpr const char* keys = "ACTIO_SERVICE_LINK_CERNERE_KEYS";
    constexpr const char* olderKeys = "ACTIO_SERVICE_LINK_CERNERE_KEY";
    const char* const given = portus::trim(setting(keys)).empty() && !portus::trim(setting(olderKeys)).empty() ? olderKeys : keys;
    config.cernereKeys = readFingerprints(given, required(given));
    config.cernereUrl = portus::trim(setting("ACTIO_SERVICE_LINK_CERNERE_URL"));
    if (!config.cernereUrl.empty() && !remoteAddress(config.cernereUrl))
        throw std::invalid_argument("ACTIO_SERVICE_LINK_CERNERE_URL must be a wss:// address without user information or a fragment");
    // "local" for this PC. Without it delegations take the same way as before.
    if (const auto concordia = std::string(portus::trim(setting("ACTIO_SERVICE_LINK_CONCORDIA"))); concordia == "local")
        config.concordiaUrl = "";
    else if (remoteAddress(concordia))
        config.concordiaUrl = concordia;
    else if (!concordia.empty())
        throw std::invalid_argument("ACTIO_SERVICE_LINK_CONCORDIA must be local or start with wss://");
    config.clientId = required("CERNERE_PROJECT_CLIENT_ID");
    config.clientSecret = required("CERNERE_PROJECT_CLIENT_SECRET");
    return config;
}

struct ServiceLink::Impl {
    Impl(const ServiceLinkConfig& config, const portus::HttpServerOptions& options, wire::Setting setting)
        : trust("actio", {.service = cernere, .keys = config.cernereKeys}), desk(options, std::move(setting)) {
        celeritas::NodeOptions setup;
        setup.service = trust.self();
        setup.local_name = config.localName;
        setup.identity = identityFrom(config.privateKey);
        const auto ownKey = celeritas::public_key_sha256(setup.identity.certificate_pem).value();
        setup.peer_check = [this](const celeritas::PeerKey& key) { return trust.service_for_key(key.sha256); };
        // No proof of a user is taken: nothing here would hear that it was revoked.
        setup.verify = [this](const celeritas::Credentials& call) -> std::optional<celeritas::Caller> {
            if (!call.subject_auth.empty() || !trust.accepts({call.service_auth, call.connected_service, call.connected_key}))
                return std::nullopt;
            return celeritas::Caller{.service = call.connected_service};
        };
        for (const auto& operation : wire::operations())
            setup.operations.push_back({.number = operation.number, .contract_versions = {wire::contractVersion},
                .errors = contractErrors, .handle = [this, &operation](celeritas::Request&& request, const celeritas::Reply& reply) {
                    serve(operation, request, reply);
                }});
        setup.log = logLink;
        auto started = celeritas::Node::start(std::move(setup));
        if (!started.node) throw std::runtime_error("the service link cannot open (" + std::string(celeritas::to_string(started.error)) + ')');
        node = std::move(started.node);
        openSession(config, ownKey);
        if (config.concordiaUrl)
            delegations = std::make_shared<wire::ConcordiaDesk>(
                node->peer({.service = "concordia", .local_name = config.concordiaLocalName, .url = *config.concordiaUrl}), *session);
        logLink("open; own key " + ownKey);
    }

    ~Impl() { stop(); }
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    void stop() {
        node->stop();
        if (delegations) delegations->stop();
        if (session) session->stop();
    }

    // Cernere says who may connect and call. Until it has, nobody but Cernere comes in.
    void openSession(const ServiceLinkConfig& config, const std::string& ownKey) {
        portus::ServiceSessionOptions options;
        options.client_id = config.clientId;
        options.client_secret = config.clientSecret;
        options.key_sha256 = ownKey;
        const auto peer = node->peer({.service = cernere, .local_name = config.cernereLocalName, .url = config.cernereUrl});
        options.call = [peer](portus::ServiceLinkOperation operation, const std::string& auth, const Json& params,
                              std::chrono::milliseconds wait) -> portus::ServiceLinkAnswer {
            auto answer = peer.call({.operation = std::to_underlying(operation), .contract_version = portus::kServiceLinkVersion,
                                     .service_auth = auth, .params = portus::cbor_encode(params).bytes.value()}, wait);
            if (answer.body) return {std::move(answer.body), {}};
            return {std::nullopt, answer.refused ? answer.refused->message : answer.reason};
        };
        options.changed = [this] { node->recheck_peers(); };
        options.log = logLink;
        session = std::make_unique<portus::ServiceSession>(trust, std::move(options));
        session->start();
    }

    void serve(const wire::Operation& operation, const celeritas::Request& request, const celeritas::Reply& reply) const {
        auto answer = trust.has_scope(request.caller.service, operation.scope)
            ? desk.answer(operation, request.params, request.caller.service)
            : wire::Answer{{}, wire::Refused{wire::Failure::Forbidden, false, "the caller lacks " + std::string(operation.scope)}};
        logLink(request.caller.service + ' ' + std::string(operation.name) + (answer.refused ? " refused" : " ok"));
        if (!answer.refused) return void(reply.finish(std::move(answer.body)));
        reply.refuse({.code = std::to_underlying(answer.refused->code), .retryable = answer.refused->retryable,
                      .message = std::move(answer.refused->message)});
    }

    // The node's threads use the trust and the desk, and the session's thread uses the node.
    portus::ServiceTrust trust;
    const wire::Desk desk;
    std::unique_ptr<celeritas::Node> node;
    std::unique_ptr<portus::ServiceSession> session;
    std::shared_ptr<wire::ConcordiaDesk> delegations;
};

ServiceLink::ServiceLink(const ServiceLinkConfig& config, const portus::HttpServerOptions& options,
                         std::function<std::string(const std::string&)> setting)
    : impl_(std::make_unique<Impl>(config, options, std::move(setting))) {}
ServiceLink::~ServiceLink() = default;
std::shared_ptr<DelegationDesk> ServiceLink::delegations() const { return impl_->delegations; }
void ServiceLink::stop() { impl_->stop(); }
}
