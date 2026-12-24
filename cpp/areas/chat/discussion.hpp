// Domain: external-modules
#pragma once
#include "records.hpp"
#include "remote.hpp"

namespace actio::chat {
// Message order: by time, then by ID.
bool earlier(const portus::Json& a, const portus::Json& b);
// The stored messages of one channel, oldest first.
std::vector<portus::Json> conversation(Tx& tx, std::string_view team, std::string_view channel);
std::vector<portus::Json> conversation(Records& records, std::string_view team, std::string_view channel);
// Whether Discutere is configured.
bool discussionConfigured(const Services& services);

// Ask Discutere whether to join the channel's discussion and queue its proposal. Discutere decides on taking
// part; Actio owns the consent, the current conversation and the delivery.
void considerDiscussion(Records& records, const Remote& remote, const portus::Json& connection,
                        const portus::Json& setting, std::int64_t now);
}
