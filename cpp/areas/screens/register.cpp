// The screens. The server builds finished HTML from its own API, so a browser needs no script to show or change anything.
#include <array>
#include "actio/area.hpp"
#include "actio/local_owner.hpp"
#include "screen.hpp"

namespace actio {
namespace {
// Typing an address, a bookmark and a link in another app are all plain visits. Opening a page changes nothing and
// frames stay forbidden, so a visit from another site passes the boundary as an address typed by hand does.
portus::Reply admitVisit(portus::RequestContext& request, const portus::Next& next) {
    if (request.method == "GET" && !request.path.starts_with("/api/") && request.headers.get("sec-fetch-mode") == "navigate"
        && request.headers.get("sec-fetch-dest") == "document" && !request.headers.find("origin")) {
        portus::Headers headers;
        for (const auto& [name, value] : request.headers.all()) headers.add(name, name == "sec-fetch-site" ? "none" : value);
        request.headers = std::move(headers);
    }
    return next();
}
}

void register_screens(Area& area) {
    area.middleware(240, admitVisit);
    // Tells the caller's open screens that the list is out of date, whichever screen or API client changed it.
    area.middleware(650, [services = area.sharedServices()](portus::RequestContext& request, const portus::Next& next) {
        static constexpr std::array<std::pair<std::string_view, std::string_view>, 2> news{{
            {"/api/tasks", "tasks.changed"}, {"/api/groups", "groups.changed"}}};
        auto reply = next();
        if (request.method == "GET" || reply.status >= 300) return reply;
        for (const auto& [path, name] : news) {
            if (!request.path.starts_with(path) || (request.path.size() > path.size() && request.path[path.size()] != '/')) continue;
            auto user = request.state.at("userId").as_string();
            if (user.empty() && services->localMode) user = local_owner_id;
            if (!user.empty()) services->push->notify({std::move(user)}, name, portus::Json::object());
        }
        return reply;
    });
    screens::Screens screens(area);
    screens::addMenuScreen(screens);
    screens::addTaskScreens(screens);
    screens::addGroupScreens(screens);
    screens::addNotificationScreens(screens);
}
}
