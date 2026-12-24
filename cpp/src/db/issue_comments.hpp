// Domain: task-modules
#pragma once
#include "issue_target.hpp"

namespace actio {
portus::Json issueCommentCreated(std::string_view id, std::string_view author, const portus::Json& input);
portus::Json readIssueComments(portus::DbConnection&, portus::DbDeadline, const access::TaskViewer&, const IssueTarget&);
portus::Json createIssueComment(portus::DbConnection&, portus::DbDeadline, const access::TaskViewer& author, const portus::Json&);
portus::Json updateIssueComment(portus::DbConnection&, portus::DbDeadline, std::string_view author, std::string_view id, const portus::Json&);
portus::Json deleteIssueComment(portus::DbConnection&, portus::DbDeadline, std::string_view author, std::string_view id);
}
