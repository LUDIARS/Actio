// The screens. The server builds finished HTML from its own API, so a browser needs no script to show or change anything.
#include "actio/area.hpp"
#include "actio/local_owner.hpp"
#include "plain.hpp"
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

// The news that a successful change of this address is, or nothing. Screens ask for it with data-live.
std::string_view changedLists(std::string_view path) {
    const auto below = [&](std::string_view root) { return path.starts_with(root) && (path.size() == root.size() || path[root.size()] == '/'); };
    if (below("/api/tasks")) return "tasks.changed";
    if (below("/api/groups")) return "groups.changed";
    // Checking a text or a reminder changes nothing that a list shows.
    if (below("/api/pm") && !path.ends_with("/validate") && !path.ends_with("/reminders/test")) return "pm.changed";
    return {};
}
}

void register_screens(Area& area) {
    area.middleware(240, admitVisit);
    // Tells the caller's open screens that the list is out of date, whichever screen or API client changed it.
    area.middleware(650, [services = area.sharedServices()](portus::RequestContext& request, const portus::Next& next) {
        auto reply = next();
        const auto event = request.method == "GET" || reply.status >= 300 ? std::string_view() : changedLists(request.path);
        if (!event.empty()) {
            auto user = request.state.at("userId").as_string();
            if (user.empty() && services->localMode) user = local_owner_id;
            if (!user.empty()) services->push->notify({std::move(user)}, event, portus::Json::object());
        }
        return reply;
    });
    screens::Screens screens(area);
    screens::addMenuScreen(screens);
    screens::addTaskScreens(screens);
    screens::addPublicIssueScreen(area);
    screens::addAdminScreens(screens);
    screens::addDeclaredScreens(screens);
    screens::addDashboardScreen(area, screens);
    screens::addHelpScreen(screens);
    screens::addProfileScreen(screens);
    screens::addApiKeyScreen(screens);
    screens::addPmScreens(screens);
    screens::addGroupScreens(screens);
    screens::addNotificationScreens(screens);
    screens::addChatScreens(screens);
    screens::addPlanningScreens(screens);
    screens::addGuidanceForms(screens);
    screens::addLoginScreens(area, screens);
}
}
