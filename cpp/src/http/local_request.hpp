#pragma once
#include <functional>
#include <string>
#include <string_view>
#include "portus/http_message.hpp"

namespace actio {
// The parts of the loopback check that the tunnel check shares (src/auth/local-mode-policy.ts).

// A canonical numeric 127.x address, ::1, or an IPv4-mapped 127.x address.
bool isLoopbackAddress(std::string_view address);
// An http(s) URL without credentials whose host is localhost or a loopback address.
bool isLocalUrl(const std::string& value);
// Only a same-origin fetch, or a client that sends no fetch metadata, may act for the person at this PC.
bool isSameOriginFetch(const portus::Headers& headers);
// Refuse settings that contradict a loopback deployment. Throws std::invalid_argument naming the key only.
void requireLoopbackSettings(const std::function<std::string(const std::string&)>& setting);
}
