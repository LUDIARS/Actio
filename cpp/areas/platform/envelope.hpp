// Domain: service-runtime
#pragma once
// What every answer carries whatever route produced it: request id, access log, CORS, security headers, and
// Node's bodies for an unknown address, broken JSON and an uncaught failure.
#include <exception>
#include <optional>
#include <string>
#include "actio/area.hpp"

namespace actio::platform {
struct EnvelopePolicy {
    std::string origin;         // The only browser origin that receives Access-Control-Allow-Origin.
    bool production = false;    // NODE_ENV=production: adds HSTS and hides failure messages.
    bool localMode = false;     // Node's local mode marks every private answer no-store.
};
EnvelopePolicy readEnvelopePolicy(const Services& services);

// The answer for a failure no handler dealt with.
portus::Reply failureReply(const std::exception_ptr& failure, bool production);
portus::Reply notFoundReply();

// Hono's cors(): the allow-origin header appears only when the caller's origin matches.
void addCorsHeaders(const EnvelopePolicy& policy, const std::string& origin, portus::Reply& reply);
portus::Reply preflightReply(const EnvelopePolicy& policy, const portus::Headers& request);
void addSecurityHeaders(const EnvelopePolicy& policy, bool publicRead, portus::Reply& reply);

// One line per request: "[http] {...}", with -warn from 400 and -error from 500.
std::string accessLine(const std::string& at, const std::string& method, const std::string& path, int status,
                       std::int64_t durationMs, const std::string& user);

// `<platform>:<userId>` from X-Actio-Acting-For, or nothing when the claim is malformed.
std::optional<std::string> parseActingFor(const std::string& value);
// Whether Node's acting-for middleware runs for this address at all.
bool recordsActingFor(const std::string& method, const std::string& path);

void addEnvelope(Area& area);
}
