#pragma once
#include "actio/local_access.hpp"
#include "augur/contract_runtime.hpp"
#include "portus/http.hpp"

namespace actio::contracts {
inline const auto pm_operations_contract = augur::post_only(
    [](const portus::Reply& reply, const portus::RequestContext& request, bool localMode,
       const auto&, std::string_view method, std::string_view) {
        if (!localMode) return reply.status == 401;
        if (!allowsLocalOwner(request)) return reply.status == 403;

        const auto body = portus::Json::parse(reply.body);
        if (reply.status != 200) return body.at("error").is_string();
        const auto& id = request.params.at("id");
        if (method == "DELETE") return body.at("deleted") == id;
        if (method == "POST") {
            const auto& result = body.at("result");
            return result.at("created").is_number() && result.at("updated").is_number()
                && result.at("closed").is_number() && result.at("unchanged").is_number()
                && result.at("conflicts").is_number() && result.at("errors").is_array()
                && result.at("attemptedAt").is_string() && result.at("finishedAt").is_string()
                && body.find("lastSyncedAt");
        }
        const auto& status = body.at("status");
        return body.at("projectId") == id && body.find("lastSyncedAt") && body.find("lastResult")
            && (status == "idle" || status == "syncing" || status == "error");
    });
}
