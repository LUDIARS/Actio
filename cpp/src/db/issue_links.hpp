#pragma once
#include "issue_target.hpp"

namespace actio {
portus::Json readIssueLinks(portus::DbConnection&, portus::DbDeadline, const IssueTarget&);
portus::Json createIssueLink(portus::DbConnection&, portus::DbDeadline, const portus::Json&);
portus::Json deleteIssueLink(portus::DbConnection&, portus::DbDeadline, std::string_view id);
}
