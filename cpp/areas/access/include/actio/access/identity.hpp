#pragma once
// Who a request comes from: the local owner, a Cernere login, or nobody (src/auth/local-mode.ts, src/middleware/auth.ts).
#include <memory>
#include <string>
#include <string_view>
#include "actio/area.hpp"

namespace actio::access {
struct AccessState;

class AccessIdentity final : public Identity {
public:
    explicit AccessIdentity(std::shared_ptr<AccessState> state) : state_(std::move(state)) {}

    // Throws HttpReject 403 `local_access_required` when a local deployment does not know the way in.
    // A bad token is an anonymous caller, not an error.
    Principal resolve(const portus::RequestContext& request) override;

    // Node's localModeBoundary: whether a request may reach any route at all. Leaves a confirmed way through
    // Cloudflare Access in request.state for the migrated routes, which know no Identity.
    bool admit(const portus::RequestContext& request);

    // The WebSocket upgrade runs on the event loop, so this never waits for the network.
    struct Upgrade {
        enum class Kind {
            Refused,       // answer 403
            Admitted,      // `principal` may open a session
            MissingToken,  // neither the owner nor a token
            BadToken,
            Unverified,    // an Access assertion whose key is unknown: ask confirmOwner off the event loop
        };
        Kind kind = Kind::Refused;
        Principal principal;
        std::string assertion;
    };
    Upgrade resolveUpgrade(const portus::RequestHead& request, std::string_view peer);
    // May download certificates. The owner when the assertion holds, an anonymous principal otherwise.
    Principal confirmOwner(const std::string& assertion);

private:
    const std::shared_ptr<AccessState> state_;
};
}
