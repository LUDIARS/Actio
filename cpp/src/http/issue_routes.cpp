// Links, comments and custom fields of an event or a task (src/plugins/links-routes.ts, comments-routes.ts,
// custom-fields-routes.ts).
#include "actio/caller.hpp"
#include "core_areas.hpp"
#include "issue_comments.hpp"
#include "issue_field_values.hpp"
#include "issue_links.hpp"
#include "write_body.hpp"

namespace actio {
namespace {
IssueTarget target(const HttpCall& call) {
    return parseIssueTarget(call.request.params.at("type").as_string(), call.request.params.at("id").as_string());
}

template<class Operation>
HttpHandler onTarget(Operation operation) {
    return [operation](HttpCall& call) {
        const auto about = target(call);
        return privateJson(operation(call.db(), call.deadline, access::resolveTaskViewer(call), about));
    };
}

portus::Reply postComment(HttpCall& call) {
    const auto input = parseWriteBody(call.request.body);
    const auto created = createIssueComment(call.db(), call.deadline, access::resolveTaskViewer(call), input);
    call.releaseDb();
    call.services.comments->created(issueCommentCreated(created.at("id").as_string(), call.principal.id, input), call.request.log);
    return privateJson(created);
}

portus::Reply putFieldValue(HttpCall& call) {
    const auto input = parseWriteBodyOrNull(call.request.body);
    const auto& module = call.request.params.at("moduleId").as_string();
    const auto& field = call.request.params.at("fieldId").as_string();
    const auto about = target(call);
    return privateJson(putIssueFieldValue(call.db(), call.deadline, access::resolveTaskViewer(call), about, module, field,
                                          call.services.fields->find(module, field), input));
}
}

void addIssueRoutes(Area& area) {
    area.route("GET", "/api/links/{type}/{id}", Guard::user(), onTarget(readIssueLinks));
    area.route("GET", "/api/comments/{type}/{id}", Guard::user(), onTarget(readIssueComments));
    area.route("GET", "/api/custom-fields/{type}/{id}", Guard::user(), onTarget(readIssueFieldValues));
    area.route("POST", "/api/links", Guard::user(), [](HttpCall& call) {
        const auto input = parseWriteBody(call.request.body);
        return privateJson(createIssueLink(call.db(), call.deadline, access::resolveTaskViewer(call), input));
    });
    area.route("DELETE", "/api/links/{id}", Guard::user(), [](HttpCall& call) {
        return privateJson(deleteIssueLink(call.db(), call.deadline, access::resolveTaskViewer(call), call.param("id")));
    });
    area.route("POST", "/api/comments", Guard::user(), postComment);
    area.route("PATCH", "/api/comments/{id}", Guard::user(), [](HttpCall& call) {
        const auto input = parseWriteBody(call.request.body);
        return privateJson(updateIssueComment(call.db(), call.deadline, call.principal.id, call.param("id"), input));
    });
    area.route("DELETE", "/api/comments/{id}", Guard::user(), [](HttpCall& call) {
        return privateJson(deleteIssueComment(call.db(), call.deadline, call.principal.id, call.param("id")));
    });
    area.route("GET", "/api/custom-fields/definitions", Guard::user(), [](HttpCall& call) {
        return privateJson(portus::Json::object({{"fields", call.services.fields->list()}}));
    });
    area.route("PUT", "/api/custom-fields/{moduleId}/{fieldId}/{type}/{id}", Guard::user(), putFieldValue);
    area.route("DELETE", "/api/custom-fields/{moduleId}/{fieldId}/{type}/{id}", Guard::user(), [](HttpCall& call) {
        const auto about = target(call);
        return privateJson(deleteIssueFieldValue(call.db(), call.deadline, access::resolveTaskViewer(call), about,
            call.request.params.at("moduleId").as_string(), call.request.params.at("fieldId").as_string()));
    });
}
}
