// Domain: administration
#pragma once
#include <exception>
#include "augur/contract_runtime.hpp"
#include "portus/http.hpp"

namespace actio::contracts {
// An uncaught failure is always a JSON error, and production never carries a description of a 500.
inline const auto failure_reply_contract = augur::post_only(
    [](const portus::Reply& reply, const std::exception_ptr&, bool production) {
        if (reply.status < 400 || reply.status > 599) return false;
        return !(production && reply.status == 500) || reply.body == R"({"error":"Internal server error"})";
    });
}
