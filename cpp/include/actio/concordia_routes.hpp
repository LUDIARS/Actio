#pragma once
#include <memory>
#include "actio/comment_events.hpp"
#include "actio/issue_fields.hpp"
#include "portus/db.hpp"
#include "portus/http.hpp"

namespace actio {
// Register the direct-loopback Concordia HTTP surface.
void addConcordiaReadRoutes(portus::HttpServerOptions& options, bool localMode,
                            std::shared_ptr<portus::DbPool> pool,
                            std::shared_ptr<IssueFields> fields = std::make_shared<IssueFields>(),
                            std::shared_ptr<CommentEvents> events = std::make_shared<CommentEvents>());
}
