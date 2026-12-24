// Domain: chat-integration
#pragma once
// Outbound HTTP for the chat area. Nothing here retries: the caller decides what an unknown outcome means.
#include <functional>
#include <optional>
#include <string>
#include "actio/area.hpp"

namespace actio::chat {
struct Remote {
    Fetch fetch;
    // Set when the caller has gone away.
    portus::FetchCancelFlag cancel;
};

struct RemoteRequest {
    std::string method = "POST";
    std::string bearer;
    // The Authorization scheme: "Bearer" for services, "Bot" for Discord.
    std::string scheme = "Bearer";
    std::optional<std::string> body;
    std::string contentType = "application/json; charset=utf-8";
    int timeoutMs = 20'000;
};

// Transport failures become a std::runtime_error with Node's fetch message, never the address or a credential.
portus::FetchResponse send(const Remote& remote, const std::string& url, const RemoteRequest& request);

// An http(s) address without credentials, query or fragment.
bool serviceAddress(const std::string& address);
// address without one trailing slash.
std::string withoutSlash(std::string address);
// A setting that must be present (secretManager.getRequired).
std::string requiredSetting(const Services& services, const std::string& key);
}
