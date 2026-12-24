// Domain: web-frontend
#include "admin.hpp"
#include <algorithm>
#include "portus/text.hpp"
#include "portus/util.hpp"

namespace actio::screens {
ScreenHandler forAdmins(std::string title, std::string path, ScreenHandler handler) {
    return [title = std::move(title), path = std::move(path), handler = std::move(handler)](Screen& screen) {
        if (screen.call.principal.role == "admin") return handler(screen);
        const auto body = html(R"(<div class="admin-page"><h1>{}</h1><div class="card"><p class="note">管理者権限が必要です</p></div></div>)", title);
        return screen.show({title, path, path, "admin.css", body, 403});
    };
}

Html refusal(std::string_view id, const std::string& error) {
    if (error.empty()) return html(R"(<div id="{}"></div>)", id);
    return html(R"(<div id="{}"><div class="message error sticky-message" role="alert">{}</div></div>)", id, error);
}

std::string japanStamp(std::string_view iso) {
    const auto at = portus::parse_iso8601_ms(iso);
    if (!at) return {};
    auto text = portus::iso_time(*at + 9 * 60 * 60 * 1000).substr(0, 19);
    std::ranges::replace(text, '-', '/');
    std::ranges::replace(text, 'T', ' ');
    return text;
}

void addAdminScreens(Screens& screens) {
    addUserScreen(screens);
    addModuleScreen(screens);
    addSettingsScreen(screens);
    addActivityScreen(screens);
    addDatabaseScreen(screens);
    addSecretScreen(screens);
}
}
