#include "actio/access/group_activity.hpp"
#include "actio/access/identity.hpp"
#include "cernere_client.hpp"
#include "routes.hpp"
#include "user_directory.hpp"

namespace actio {
void register_access(Area& area) {
    const auto state = std::make_shared<access::AccessState>(area.sharedServices());
    area.services().identity = std::make_shared<access::AccessIdentity>(state);
    area.services().users = std::make_shared<access::CernereUsers>(access::makeCernereClient(area.sharedServices()), state);
    access::addAuthRoutes(area, state);
    access::addUserRoutes(area);
    access::addProfileRoutes(area);
    area.every("paseto-key", std::chrono::hours(6), [state](Call& call) {
        if (const auto& url = state->deployment.cernereUrl; !url.empty())
            state->pasetoKeys.refresh(call.services.fetch, url);
    }, true);
    // Runs after every area registered, so settings from the encrypted config and the vault are readable.
    area.configure([state](portus::HttpServerOptions& options) {
        const auto services = state->requireServices();
        auto deployment = access::readDeployment(services->setting, services->localMode);
        // Only main() supplies openPool. Tools and tests assemble the same table without a deployment.
        if (services->openPool) access::requireStartupSettings(deployment);
        if (!deployment.localMode) {
            // Nobody is trusted for being local here, and a proxy may present any host name, as with Node.
            options.allowed_hosts.clear();
        } else if (deployment.cfAccess) {
            const auto& host = deployment.cfAccess->publicHost;
            options.allowed_hosts.push_back(host.substr(0, host.find(':')));
        }
        access::logGroupRoutes(options, services);
        state->configure(std::move(deployment));
    });
}
}
