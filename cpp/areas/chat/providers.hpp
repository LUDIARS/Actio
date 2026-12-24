// Domain: external-modules
#pragma once
#include <memory>
#include "records.hpp"
#include "remote.hpp"
#include "transport.hpp"

namespace actio::chat {
// "concordia" or "discord". ACTIO_CHAT_MODE decides; without it a configured Concordia does.
std::string chatMode(const Services& services);
struct Providers {
    std::unique_ptr<Transport> transport;
    std::unique_ptr<IntakeReviewer> reviewer;
};
Providers chatProviders(const Services& services, const portus::Json& connection, portus::FetchCancelFlag cancel);
}
