// Domain: external-modules
#pragma once
#include <chrono>
#include <functional>
#include "portus/db.hpp"
#include "portus/http.hpp"

namespace actio {
using ConcordiaPublicGet = std::function<portus::Json(std::string_view, portus::DbDeadline)>;
ConcordiaPublicGet makeConcordiaPublicGet(std::string base);
void addPublicIssueRoutes(portus::HttpServerOptions& options, std::shared_ptr<portus::DbPool> pool,
                          ConcordiaPublicGet get,
                          std::function<portus::DbDeadline()> now = std::chrono::steady_clock::now);
}
