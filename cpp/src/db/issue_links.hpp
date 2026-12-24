// Domain: task-modules
#pragma once
#include "issue_target.hpp"

namespace actio {
portus::Json readIssueLinks(portus::DbConnection&, portus::DbDeadline, const access::TaskViewer&, const IssueTarget&);
portus::Json createIssueLink(portus::DbConnection&, portus::DbDeadline, const access::TaskViewer&, const portus::Json&);
portus::Json deleteIssueLink(portus::DbConnection&, portus::DbDeadline, const access::TaskViewer&, std::string_view id);
}
