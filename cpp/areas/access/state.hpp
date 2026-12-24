// Domain: identity-access
#pragma once
#include <set>
#include "cf_access.hpp"
#include "deployment.hpp"
#include "login.hpp"
#include "paseto_keys.hpp"
#include "session_cache.hpp"

namespace actio::access {
// Shared by the identity, the user directory and the routes of this area.
// configure() runs before the first request; everything after it may be called from any thread.
// Thread-safety: thread-safe
struct AccessState {
    explicit AccessState(std::weak_ptr<Services> services) : services(std::move(services)) {}

    // Fix the deployment policy. Runs once, after every area registered, so replaced settings count.
    void configure(Deployment value);

    std::shared_ptr<Services> requireServices() const;
    // Record who came through the tunnel, once per address and process. The address goes to the process log only.
    void auditTunnel(const char* label, const std::string& email);

    // False for an assertion that was already queued for the log.
    bool firstSight(const std::string& assertion);

    const std::weak_ptr<Services> services;
    Deployment deployment;
    std::unique_ptr<AccessVerifier> verifier;
    SessionCache sessions;
    PendingLogins logins;
    PasetoKeys pasetoKeys;

private:
    std::mutex auditMutex_;
    std::set<std::string> audited_;
    std::set<std::size_t> seen_;
};
}
