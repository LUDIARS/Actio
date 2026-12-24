// Domain: external-modules
#pragma once
#include <functional>
#include "records.hpp"
#include "transport.hpp"

namespace actio::chat {
using Now = std::function<std::int64_t()>;
// Renews the runtime lease. False stops the worker before its next external operation.
using OwnsLease = std::function<bool()>;
// Send the queued operations of one team in order. An archive waits until every log of the channel is complete.
void deliverPending(Records& records, const portus::Json& connection, Transport& transport, const Now& now,
                    const OwnsLease& ownsLease);
}
