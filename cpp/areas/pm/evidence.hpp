#pragma once
// Commits and tests that belong to a task (modules/pm/application/status-change-validation.ts).
#include "database.hpp"
#include "external.hpp"

namespace actio::pm {
struct TestMatch {
    std::vector<std::string> files;
    std::string coverage;  // found, missing or unknown
};
// repository is empty when the file list is not known.
TestMatch matchTests(const std::vector<std::string>& affected, const std::optional<std::vector<std::string>>& repository);

struct Evidence {
    portus::Json commits = portus::Json::array();
    std::vector<std::string> affected;
    TestMatch tests{{}, "unknown"};
    portus::Json error;  // null or why GitHub could not be asked
};
// Throws PmTokenError when the stored token cannot be opened; every later failure ends up in error.
Evidence collectEvidence(const Project& project, const std::string& externalId, const Services& services);
// Store the content check together with the evidence.
void recordReview(Database& database, const Project& project, const std::string& task);
// Record the evidence after the answer has gone out, as Node's validateReviewTransitions.
void reviewLater(Services& services, Project project, std::vector<std::string> tasks);
}
