// Domain: project-management
#pragma once
// GitHub and Notion. Every request goes through Services::fetch, and tokens are only ever put in a header.
#include <chrono>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include "actio/area.hpp"
#include "project.hpp"

namespace actio::pm {
// An external service failed. The message is stored in last_sync_result and shown to the user.
class ExternalError : public std::runtime_error { using std::runtime_error::runtime_error; };

// The time one piece of work had for its requests ran out. What was already sent stays sent.
class ExternalTimeout : public ExternalError { using ExternalError::ExternalError; };

// The outside for one piece of work: every request shares the same end, however many there are.
struct Outside {
    Outside(const Services& services, std::chrono::milliseconds limit)
        : services(services), until(std::chrono::steady_clock::now() + limit) {}
    const Services& services;
    std::chrono::steady_clock::time_point until;
};

struct ExternalMilestone {
    std::string externalId;
    portus::Json title, description, dueDate, state, updatedAt;
};
struct ExternalTasks {
    // {externalId, externalUrl, updatedAt} plus the tracked fields.
    std::vector<portus::Json> tasks;
    std::vector<ExternalMilestone> milestones;
};

struct GitHubConfig { std::string owner, repo, token; };
struct NotionConfig { std::string databaseId, token; };
// Decrypt the stored token. Throws PmTokenError when the key is missing or does not fit.
GitHubConfig openGitHub(const Project& project, const Services& services);
NotionConfig openNotion(const Project& project, const Services& services);

ExternalTasks fetchExternalTasks(const Project& project, const Outside& outside);
// Send one dirty task and return the tracked values the service now holds.
portus::Json writeBack(const Project& project, const portus::Json& task, const Outside& outside);

struct Commit {
    std::string hash, message, author, date;
    portus::Json json() const;
};
std::vector<Commit> searchIssueCommits(const GitHubConfig& config, const Outside& outside, std::string_view issue);
std::vector<std::string> fetchCommitFiles(const GitHubConfig& config, const Outside& outside, std::string_view sha);
// The files on the default branch. Empty when GitHub cut the list short, so nothing can be concluded from it.
std::optional<std::vector<std::string>> fetchRepositoryFiles(const GitHubConfig& config, const Outside& outside);

// Pure mappings, exposed for tests.
portus::Json taskFromIssue(const portus::Json& issue);
portus::Json taskFromPage(const portus::Json& page);
std::vector<std::string> githubLabels(const portus::Json& labels, std::string_view status, std::string_view priority);
// "GitHub API error: 401 Unauthorized", as Node words a response's status line.
std::string statusLine(int status);
// The origin requests go to. The override exists for the parity mocks and only accepts http://127.0.0.1:<port>.
std::string apiOrigin(const Services& services, const char* key, std::string_view official);
}
