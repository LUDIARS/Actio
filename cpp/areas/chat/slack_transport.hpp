// Domain: external-modules
#pragma once
#include "concordia.hpp"

namespace actio::chat {
// Slack, always through Concordia. A thread is addressed as "channel~parent timestamp".
class SlackTransport final : public Transport {
public:
    explicit SlackTransport(ConcordiaRelay relay) : api_(std::move(relay)) {}
    void validate(const portus::Json& connection) override;
    std::vector<std::string> threads(const portus::Json& connection, const std::string& channel) override;
    MessagePage messages(const portus::Json& connection, const std::string& channel, const portus::Json& cursor) override;
    std::vector<std::string> deleted(const portus::Json& connection, const std::string& channel,
                                     const std::vector<std::string>& ids) override;
    std::string deliver(const portus::Json& connection, const portus::Json& operation) override;

private:
    portus::Json channel(const std::string& id);
    std::string createChannel(const portus::Json& operation, const std::string& topic);
    std::string post(const std::string& channel, const portus::Json& operation, const std::string& text);
    ConcordiaRelay api_;
};
}
