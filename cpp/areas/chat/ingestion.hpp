// Domain: external-modules
#pragma once
#include "records.hpp"
#include "transport.hpp"

namespace actio::chat {
// Import one page of a channel, resolve the messages its intake requests name, and look for deletions among the
// stored messages. Returns whether the history has been read to its end.
bool ingestChannel(Records& records, const portus::Json& connection, Transport& transport, const std::string& channel,
                   std::int64_t now);
}
