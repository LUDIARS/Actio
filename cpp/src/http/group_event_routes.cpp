// Domain: external-modules
// Group events and timetable schedules. The rest of the groups is in cpp/areas/collab.
#include "actio/access/group_activity.hpp"
#include "core_areas.hpp"
#include "group_events.hpp"
#include "group_schedule.hpp"
#include "write_body.hpp"

namespace actio {
namespace {
using portus::Json;
using Handler = portus::Reply (*)(HttpCall&, const std::string& group);

// Node checks the membership before the event and the body.
HttpHandler forMember(Handler handler) {
    return [handler](HttpCall& call) {
        const auto group = call.param("id");
        requireGroupMember(call.db(), call.deadline, group, call.principal.id);
        return handler(call, group);
    };
}

portus::Reply created(HttpCall& call, const Json& body) {
    // Node reads the name from the old users.name column, which is empty now, and falls back to this word.
    access::logGroupEntry(*call.services.activity, call.principal.id, "Unknown", body);
    return privateJson(body, 201);
}

portus::Reply list(HttpCall& call, const std::string& group) {
    return privateJson(listGroupEvents(call.db(), call.deadline, group));
}

portus::Reply postEvent(HttpCall& call, const std::string& group) {
    const auto input = parseWriteBody(call.request.body);
    return created(call, Json::object({{"event", createGroupEvent(call.db(), call.deadline, group, call.principal.id, input)}}));
}

portus::Reply postSchedule(HttpCall& call, const std::string& group) {
    const auto input = parseWriteBody(call.request.body);
    return created(call, Json::object({{"schedule", createGroupSchedule(call.db(), call.deadline, group, call.principal.id, input)}}));
}

portus::Reply putEvent(HttpCall& call, const std::string& group) {
    const auto event = call.param("eventId");
    requireGroupEvent(call.db(), call.deadline, group, event);
    const auto input = parseWriteBody(call.request.body);
    return privateJson(Json::object({{"event", updateGroupEvent(call.db(), call.deadline, group, event, input)}}));
}

portus::Reply deleteEvent(HttpCall& call, const std::string& group) {
    return privateJson(deleteGroupEvent(call.db(), call.deadline, group, call.param("eventId")));
}
}

void addGroupEventRoutes(Area& area) {
    area.route("GET", "/api/groups/{id}/events", Guard::user(), forMember(list));
    area.route("POST", "/api/groups/{id}/events", Guard::user(), forMember(postEvent));
    area.route("PUT", "/api/groups/{id}/events/{eventId}", Guard::user(), forMember(putEvent));
    area.route("DELETE", "/api/groups/{id}/events/{eventId}", Guard::user(), forMember(deleteEvent));
    area.route("POST", "/api/groups/{id}/schedules", Guard::user(), forMember(postSchedule));
}
}
