// Domain: task-modules
#pragma once
#include "issue_target.hpp"

namespace actio {
portus::Json putIssueFieldValue(portus::DbConnection& connection, portus::DbDeadline deadline,
    const access::TaskViewer& viewer, const IssueTarget& target, std::string_view module, std::string_view field,
    const portus::Json& definition, const portus::Json& input);
portus::Json readIssueFieldValues(portus::DbConnection&, portus::DbDeadline, const access::TaskViewer&, const IssueTarget&);
portus::Json deleteIssueFieldValue(portus::DbConnection&, portus::DbDeadline, const access::TaskViewer&, const IssueTarget&,
                                   std::string_view module, std::string_view field);
}
