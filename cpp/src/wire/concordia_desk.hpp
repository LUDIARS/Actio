// Domain: service-link
#pragma once
#include <celeritas/chain_client.hpp>
#include <celeritas/node.hpp>
#include <cstdint>
#include <shared_mutex>
#include "actio/delegation.hpp"

namespace portus { class ServiceSession; }

namespace actio::wire {
enum class DelegationOperation : std::uint16_t { Submit = 0x0c01, Watch = 0x0c02, Read = 0x0c03 };
inline constexpr std::uint16_t delegationVersion = 1;

// Concordia's delegations over the service link.
class ConcordiaDesk final : public DelegationDesk {
public:
    // The session must live until stop() has returned.
    ConcordiaDesk(const celeritas::Peer& peer, portus::ServiceSession& session);
    portus::Json submit(const portus::Json& request) override;
    std::vector<portus::Json> read(const std::vector<std::string>& ids) override;
    void watch(const std::string& id, std::function<void()> moved, std::function<void()> ended) override;

    // Ends every watch and waits for the calls under way. Stop the node first, so that they return at once.
    void stop();

private:
    portus::Json ask(DelegationOperation operation, const portus::Json& params);
    std::string credential();

    const celeritas::Peer peer_;
    // Held shared while the session or the chains are in use.
    std::shared_mutex use_;
    portus::ServiceSession* session_;
    celeritas::ChainClient chains_;
};
}
