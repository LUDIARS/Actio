// Domain: external-modules
#pragma once
#include "discord_transport.hpp"
#include "remote.hpp"
#include "transport.hpp"

namespace actio::chat {
// Concordia's chat relay. It owns the provider credentials; there is no direct fallback when it fails.
class ConcordiaRelay {
public:
    ConcordiaRelay(Remote remote, std::string base, std::string key, const portus::Json& connection);
    // DiscordRest requests that never contact Discord directly.
    DiscordRest discord() const;
    // One Slack Web API method. ChatError when Concordia or Slack refuses it.
    portus::Json slack(const std::string& method, const portus::Json& body) const;

private:
    portus::FetchResponse request(const std::string& path, const std::string& method, const portus::Json& body) const;
    Remote remote_;
    std::string base_, key_;
    portus::Json connection_;
};

// Reviews by Concordia's queue.
class ConcordiaReviewer final : public IntakeReviewer {
public:
    ConcordiaReviewer(Remote remote, std::string base, std::string key);
    portus::Json review(const std::string& content, const std::vector<std::string>& existingTitles) override;

private:
    Remote remote_;
    std::string base_, key_;
};

// Reviews by an OpenAI-compatible service. Without one, a person has to review; that is never a passed review.
class ConfiguredReviewer final : public IntakeReviewer {
public:
    ConfiguredReviewer(Remote remote, Setting setting) : remote_(std::move(remote)), setting_(std::move(setting)) {}
    portus::Json review(const std::string& content, const std::vector<std::string>& existingTitles) override;

private:
    Remote remote_;
    Setting setting_;
};
}
