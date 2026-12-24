// Domain: chat-integration
#include "providers.hpp"
#include "concordia.hpp"
#include "slack_transport.hpp"
#include "text.hpp"

namespace actio::chat {
std::string chatMode(const Services& services) {
    const auto configured = services.setting("ACTIO_CHAT_MODE");
    if (configured == "concordia" || configured == "discord") return configured;
    if (!configured.empty()) throw ChatError("ACTIO_CHAT_MODE が不正です", 503);
    return services.setting("CONCORDIA_URL").empty() ? "discord" : "concordia";
}

Providers chatProviders(const Services& services, const portus::Json& connection, portus::FetchCancelFlag cancel) {
    const Remote remote{services.fetch, std::move(cancel)};
    if (chatMode(services) == "concordia") {
        const auto base = requiredSetting(services, "CONCORDIA_URL"), key = requiredSetting(services, "ACTIO_CHAT_SHARED_SECRET");
        ConcordiaRelay relay(remote, base, key, connection);
        std::unique_ptr<Transport> transport;
        if (textAt(connection, "platform") == "discord") transport = std::make_unique<DiscordTransport>(relay.discord());
        else transport = std::make_unique<SlackTransport>(std::move(relay));
        return {std::move(transport), std::make_unique<ConcordiaReviewer>(remote, base, key)};
    }
    if (textAt(connection, "platform") != "discord") throw ChatError("Ccなしの配備ではDiscord Botを登録してください", 400);
    const auto& reference = textAt(connection, "tokenRef");
    if (reference.empty()) throw ChatError("Discord Botのシークレット参照を設定してください", 400);
    return {std::make_unique<DiscordTransport>(DiscordRest::direct(remote, requiredSetting(services, reference))),
            std::make_unique<ConfiguredReviewer>(remote, services.setting)};
}
}
