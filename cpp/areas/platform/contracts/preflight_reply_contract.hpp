// Domain: administration
#pragma once
#include "augur/contract_runtime.hpp"
#include "portus/http.hpp"

namespace actio::platform { struct EnvelopePolicy; }

namespace actio::contracts {
// A preflight is an empty 204, and names an origin only when the caller sent that origin (or all are allowed).
inline const auto preflight_reply_contract = augur::post_only(
    [](const portus::Reply& reply, const platform::EnvelopePolicy&, const portus::Headers& request) {
        if (reply.status != 204 || !reply.body.empty()) return false;
        for (const auto& [name, value] : reply.headers) {
            if (name == "Access-Control-Allow-Origin" && value != "*" && value != request.get("origin")) return false;
        }
        return true;
    });
}
