// Domain: sprint-human-gates
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/crypto.hpp"
#include "portus/json.hpp"

namespace actio::contracts {
inline const auto backlog_fingerprint = augur::post_only(
    [](const std::string& result, const portus::Json& row) {
        // Ordinary rows can be checked with Portus's independent serializer.
        // The boundary test supplies Node fixtures for fractional numbers and special escapes.
        if (row.at("slackDays").is_null()) {
            const auto encoded = row.dump();
            if (!encoded.contains("\\u") && !encoded.contains("\\b") && !encoded.contains("\\f"))
                return result == portus::hex(portus::sha256(encoded));
        }
        return result.size() == 64 && result.find_first_not_of("0123456789abcdef") == std::string::npos;
    });
}
