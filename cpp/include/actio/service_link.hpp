// Domain: service-link
#pragma once
// The entrance for other LUDIARS services: this service's place in Celeritas on this PC. It opens only when it has its own
// key (ACTIO_SERVICE_LINK_KEY), and everything HTTP offers stays as it is. Contract: spec/interface/service-link.md.
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace portus { struct HttpServerOptions; }

namespace actio {
class DelegationDesk;

struct ServiceLinkConfig {
    std::string privateKey;    // Ed25519, PEM. Secret
    std::vector<std::string> cernereKeys;    // SHA-256 of Cernere's public keys, lower case hex. Two while Cernere changes its key
    std::string cernereUrl;    // wss://…; empty when Cernere runs on this PC
    std::string clientId;
    std::string clientSecret;  // Secret
    // Where Concordia takes delegations: empty on this PC, otherwise wss://…. Unset: over HTTP, as before.
    std::optional<std::string> concordiaUrl;
    // The names on this PC. Tests give their own, so that two runs never meet.
    std::string localName = "actio";
    std::string cernereLocalName = "cernere";
    std::string concordiaLocalName = "concordia";
};

// Nothing without ACTIO_SERVICE_LINK_KEY. With it, a missing or malformed setting throws std::invalid_argument, whose text
// names the setting and never its value.
std::optional<ServiceLinkConfig> readServiceLinkConfig(const std::function<std::string(const std::string&)>& setting);

// Open from construction until stop(). A request runs through the same middlewares and handlers as its HTTP address.
// Thread-safety: thread-compatible
class ServiceLink {
public:
    // Copies the routes and middlewares, so hand over the options after the last change to them. Throws when it cannot open.
    // `setting` is read while requests run, from several threads.
    ServiceLink(const ServiceLinkConfig& config, const portus::HttpServerOptions& options,
                std::function<std::string(const std::string&)> setting);
    ~ServiceLink();
    ServiceLink(const ServiceLink&) = delete;
    ServiceLink& operator=(const ServiceLink&) = delete;

    // Empty without ServiceLinkConfig::concordiaUrl. May outlive the link; its requests are then unsettled.
    std::shared_ptr<DelegationDesk> delegations() const;

    // Waits for the handlers that are running. Call after the HTTP server has stopped.
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
