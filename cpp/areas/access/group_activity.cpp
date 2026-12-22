#include "actio/access/group_activity.hpp"
#include "actio/local_owner.hpp"

namespace actio::access {
void logGroupEntry(ActivityLog& log, std::string_view userName, const portus::Json& answer) {
    const bool event = answer.at("event").is_object();
    if (!event && !answer.at("schedule").is_object()) return;
    const auto& title = answer.at(event ? "event" : "schedule").at("title").as_string();
    log.write(local_owner_id, userName, "グループ予定追加",
              (event ? "グループ個別予定「" : "グループ予定「") + title + "」が追加されました");
}

void logGroupRoutes(portus::HttpServerOptions& options, const std::shared_ptr<Services>& services) {
    for (auto& route : options.routes) {
        if (route.method != "POST" || (route.path != "/api/groups/{id}/events" && route.path != "/api/groups/{id}/schedules"))
            continue;
        route.handler = [services, handler = std::move(route.handler)](portus::RequestContext& request) {
            auto reply = handler(request);
            // Node reads the name from the old users.name column, which is empty now, and falls back to this word.
            if (reply.status == 201) logGroupEntry(*services->activity, "Unknown", portus::Json::parse(reply.body));
            return reply;
        };
    }
}
}
