// Domain: chat-integration
#pragma once
#include <functional>
#include <optional>
#include "remote.hpp"
#include "transport.hpp"

namespace actio::chat {
// Discord's REST API, either directly with a Bot token or relayed by Concordia.
class DiscordRest {
public:
    // Sends one request for a path below /api/v10. The body is null when there is none.
    using Request = std::function<portus::FetchResponse(const std::string& path, const std::string& method,
                                                        const portus::Json& body)>;
    explicit DiscordRest(Request request) : request_(std::move(request)) {}
    static DiscordRest direct(Remote remote, const std::string& token);
    // Null for 204. ChatError 400 for a refusal and 503 for any other status.
    portus::Json call(const std::string& path, const std::string& method = "GET", const portus::Json& body = {}) const;

private:
    Request request_;
};

// Splits at line ends where possible, never inside a surrogate pair. Sizes count UTF-16 units.
std::vector<std::string> splitChatText(std::string_view text, std::size_t limit = 1750);

class DiscordTransport final : public Transport {
public:
    explicit DiscordTransport(DiscordRest rest) : rest_(std::move(rest)) {}
    void validate(const portus::Json& connection) override;
    std::vector<std::string> threads(const portus::Json& connection, const std::string& channel) override;
    MessagePage messages(const portus::Json& connection, const std::string& channel, const portus::Json& cursor) override;
    std::vector<std::string> deleted(const portus::Json& connection, const std::string& channel,
                                     const std::vector<std::string>& ids) override;
    portus::Json sourceMessage(const portus::Json& connection, const std::string& channel, const std::string& message) override;
    std::string deliver(const portus::Json& connection, const portus::Json& operation) override;

private:
    portus::Json channel(const portus::Json& connection, const std::string& id);
    void identify();
    std::string createChannel(const portus::Json& connection, const portus::Json& operation);
    std::string createThread(const portus::Json& operation);
    std::string archive(const portus::Json& connection, const portus::Json& channel, const std::string& sprint);
    std::string post(const portus::Json& operation);
    std::optional<std::string> findMessage(const std::string& channel, const std::string& marker, const std::string& createdAt);

    DiscordRest rest_;
    std::string me_;
};
}
