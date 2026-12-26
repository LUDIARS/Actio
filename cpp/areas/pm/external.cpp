// Domain: project-management
#include "external.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include "pm_token_box.hpp"
#include "pm_tracked_task.hpp"
#include "portus/url.hpp"
#include "portus/util.hpp"

namespace actio::pm {
namespace {
using portus::Json;
constexpr int timeoutMs = 30'000;
constexpr int pageSize = 100;
constexpr int maxPages = 100;
constexpr int maxCommits = 20;
constexpr std::size_t maxResponseBytes = 64 * 1024 * 1024;
constexpr auto githubAccept = "application/vnd.github.v3+json";

std::string escaped(std::string_view value) { return portus::percent_encode_component(value); }
bool oneOf(std::string_view value, std::initializer_list<std::string_view> options) {
    return std::ranges::find(options, value) != options.end();
}
Json textOrNull(const Json& value) { return value.is_string() ? value : Json(); }
bool truthy(const Json& value) {
    return !value.is_null() && value != Json(false) && value != Json(0) && value != Json("");
}

int timeLeft(const Outside& outside) {
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(outside.until - std::chrono::steady_clock::now());
    if (left.count() <= 0) throw ExternalTimeout("外部のサービスを待つ時間の上限に達しました");
    return static_cast<int>(std::min<std::chrono::milliseconds::rep>(left.count(), timeoutMs));
}

// Node's fetch follows redirects, and GitHub answers 301 for a renamed repository. Follow only within the same
// origin, so the token never reaches another host.
portus::FetchResponse send(const Outside& outside, const std::string& origin, std::string path, portus::FetchRequest request) {
    // GitHub refuses requests without a User-Agent. Node's fetch adds these two headers by itself.
    request.headers.emplace_back("User-Agent", "Actio");
    if (std::ranges::none_of(request.headers, [](const auto& header) { return header.first == "Accept"; }))
        request.headers.emplace_back("Accept", "*/*");
    request.max_response_bytes = maxResponseBytes;
    request.return_redirects = true;
    request.ignore_body = request.method == "PATCH";  // Only the status of a write is used.
    try {
        for (int hop = 0; hop < 5; ++hop) {
            request.timeout_ms = timeLeft(outside);
            auto response = outside.services.fetch(origin + path, request);
            if (!oneOf(std::to_string(response.status), {"301", "302", "303", "307", "308"})) return response;
            const std::string location(response.headers.get("location"));
            if (location.starts_with('/') && !location.starts_with("//")) path = location;
            else if (location.starts_with(origin + '/')) path = location.substr(origin.size());
            else throw ExternalError("fetch failed");
            if (response.status == 303) {
                request.method = "GET";
                request.body.clear();
            }
        }
    } catch (const portus::FetchCancelled&) {
        throw;  // The process is ending. That says nothing about the service.
    } catch (const OutboundBusy&) {
        throw;
    } catch (const portus::FetchError& error) {
        timeLeft(outside);
        // The two messages Node's fetch gives.
        throw ExternalError(std::string_view(error.what()) == "timeout" ? "The operation was aborted due to timeout" : "fetch failed");
    }
    throw ExternalError("fetch failed");
}

Json parsed(const portus::FetchResponse& response, const std::string& failure) {
    if (!response.ok()) throw ExternalError(failure + ": " + statusLine(response.status));
    try {
        return Json::parse(response.body);
    } catch (const portus::JsonError&) {
        throw ExternalError(failure + ": the response is not JSON");
    }
}

Json githubGet(const GitHubConfig& config, const Outside& outside, std::string path, const char* accept) {
    portus::FetchRequest request;
    request.headers = {{"Authorization", "Bearer " + config.token}, {"Accept", accept}};
    return parsed(send(outside, apiOrigin(outside.services, "ACTIO_PM_GITHUB_API_URL", "https://api.github.com"), std::move(path),
                       std::move(request)), "GitHub API error");
}

std::string issuesPath(const GitHubConfig& config) { return "/repos/" + config.owner + '/' + config.repo; }
std::string repoPath(const GitHubConfig& config) { return "/repos/" + escaped(config.owner) + '/' + escaped(config.repo); }

const Json::Array& listOf(const Json& value, const char* service) {
    if (!value.is_array()) throw ExternalError(std::string(service) + " API error: unexpected response");
    return value.items();
}

Json dayOf(const Json& timestamp) {
    if (!timestamp.is_string()) return {};
    const auto& text = timestamp.as_string();
    return Json(text.substr(0, text.find('T')));
}

[[noreturn]] void tooMany() {
    throw ExternalError("外部の件数が上限 (" + std::to_string(pageSize * maxPages) + " 件) を超えています");
}

// Every page of a GitHub list, in order.
Json::Array everyPage(const GitHubConfig& config, const Outside& outside, const std::string& path) {
    Json::Array all;
    for (int page = 1; page <= maxPages; ++page) {
        const auto data = githubGet(config, outside, path + "&per_page=" + std::to_string(pageSize) + "&page="
            + std::to_string(page), githubAccept);
        const auto& items = listOf(data, "GitHub");
        all.insert(all.end(), items.begin(), items.end());
        if (items.size() < static_cast<std::size_t>(pageSize)) return all;
    }
    tooMany();
}

ExternalTasks fetchGitHub(const GitHubConfig& config, const Outside& outside) {
    ExternalTasks result;
    // Pull requests appear in the issue list too.
    for (const auto& issue : everyPage(config, outside, issuesPath(config) + "/issues?state=all"))
        if (!truthy(issue.at("pull_request"))) result.tasks.push_back(taskFromIssue(issue));
    for (const auto& milestone : everyPage(config, outside, issuesPath(config) + "/milestones?state=all"))
        result.milestones.push_back({milestone.at("number").dump(), milestone.at("title"), textOrNull(milestone.at("description")),
                                     dayOf(milestone.at("due_on")), milestone.at("state"), milestone.at("updated_at")});
    return result;
}

portus::HeaderList notionHeaders(const NotionConfig& config) {
    return {{"Authorization", "Bearer " + config.token}, {"Notion-Version", "2022-06-28"}, {"Content-Type", "application/json"}};
}

std::string notionOrigin(const Services& services) {
    return apiOrigin(services, "ACTIO_PM_NOTION_API_URL", "https://api.notion.com");
}

ExternalTasks fetchNotion(const NotionConfig& config, const Outside& outside) {
    ExternalTasks result;
    std::string cursor;
    for (int page = 0; page < maxPages; ++page) {
        auto body = Json::object({{"page_size", pageSize}});
        if (!cursor.empty()) body.set("start_cursor", cursor);
        portus::FetchRequest request;
        request.method = "POST";
        request.headers = notionHeaders(config);
        request.body = body.dump();
        const auto data = parsed(send(outside, notionOrigin(outside.services), "/v1/databases/" + config.databaseId + "/query",
                                      std::move(request)), "Notion API error");
        for (const auto& found : listOf(data.at("results"), "Notion")) result.tasks.push_back(taskFromPage(found));
        cursor = data.at("next_cursor").as_string();
        if (!truthy(data.at("has_more")) || cursor.empty()) return result;
    }
    tooMany();
}

// The first property a page has among the accepted names.
const Json& property(const Json& page, std::initializer_list<const char*> names) {
    static const Json missing;
    for (const auto* name : names)
        if (const auto* found = page.at("properties").find(name); found && truthy(*found)) return *found;
    return missing;
}

std::string plainText(const Json& property) {
    std::string text;
    const auto& parts = truthy(property.at("title")) ? property.at("title") : property.at("rich_text");
    for (const auto& part : parts.items()) text += part.at("plain_text").as_string();
    return text;
}

Json names(const Json& list) {
    auto result = Json::array();
    for (const auto& item : list.items())
        if (item.at("name").is_string()) result.push_back(item.at("name"));
    return result;
}
}

std::string statusLine(int status) {
    static constexpr std::array<std::pair<int, std::string_view>, 22> reasons{{
        {400, "Bad Request"}, {401, "Unauthorized"}, {402, "Payment Required"}, {403, "Forbidden"}, {404, "Not Found"},
        {405, "Method Not Allowed"}, {406, "Not Acceptable"}, {408, "Request Timeout"}, {409, "Conflict"}, {410, "Gone"},
        {412, "Precondition Failed"}, {413, "Payload Too Large"}, {415, "Unsupported Media Type"},
        {422, "Unprocessable Entity"}, {423, "Locked"}, {429, "Too Many Requests"},
        {451, "Unavailable For Legal Reasons"}, {500, "Internal Server Error"}, {501, "Not Implemented"},
        {502, "Bad Gateway"}, {503, "Service Unavailable"}, {504, "Gateway Timeout"}}};
    const auto found = std::ranges::find(reasons, status, &std::pair<int, std::string_view>::first);
    return std::to_string(status) + ' ' + (found == reasons.end() ? std::string() : std::string(found->second));
}

std::string apiOrigin(const Services& services, const char* key, std::string_view official) {
    const auto value = services.setting(key);
    if (value.empty()) return std::string(official);
    portus::Url url;
    if (!portus::parse_url(value, url) || url.scheme != "http" || url.host != "127.0.0.1" || !url.userinfo.empty() || url.target != "/")
        throw ExternalError(std::string(key) + " must be http://127.0.0.1:<port>");
    return url.origin();
}

GitHubConfig openGitHub(const Project& project, const Services& services) {
    const auto& config = project.sourceConfig;
    return {config.at("owner").as_string(), config.at("repo").as_string(),
            openPmToken(config.at("token").as_string(), services.setting("ACTIO_CONFIG_KEY"))};
}

NotionConfig openNotion(const Project& project, const Services& services) {
    const auto& config = project.sourceConfig;
    return {config.at("databaseId").as_string(), openPmToken(config.at("token").as_string(), services.setting("ACTIO_CONFIG_KEY"))};
}

Json taskFromIssue(const Json& issue) {
    const auto labels = names(issue.at("labels"));
    const auto has = [&](std::initializer_list<std::string_view> wanted) {
        return std::ranges::any_of(labels.items(), [&](const Json& label) { return oneOf(label.as_string(), wanted); });
    };
    auto assignees = Json::array();
    for (const auto& assignee : issue.at("assignees").items())
        if (assignee.at("login").is_string()) assignees.push_back(assignee.at("login"));
    const auto& milestone = issue.at("milestone");
    return Json::object({
        {"externalId", issue.at("number").dump()}, {"externalUrl", textOrNull(issue.at("html_url"))},
        {"title", issue.at("title")}, {"description", issue.at("body")},
        {"status", issue.at("state") == Json("closed") ? "closed" : has({"in-review", "review"}) ? "review"
            : has({"in-progress", "wip"}) ? "in_progress" : "open"},
        {"priority", has({"critical", "P0"}) ? "critical" : has({"high", "P1"}) ? "high" : has({"low", "P3"}) ? "low" : "medium"},
        {"assignees", std::move(assignees)}, {"labels", labels}, {"dueDate", dayOf(milestone.at("due_on"))},
        {"milestoneExternalId", truthy(milestone) ? Json(milestone.at("number").dump()) : Json()},
        {"milestoneName", textOrNull(milestone.at("title"))}, {"updatedAt", issue.at("updated_at")}});
}

Json taskFromPage(const Json& page) {
    const auto title = plainText(property(page, {"Name", "Title", "タイトル"}));
    const auto description = plainText(property(page, {"Description", "説明"}));
    const auto& statusProperty = property(page, {"Status", "ステータス"});
    const auto& statusName = statusProperty.at("status").at("name").as_string();
    const auto status = portus::to_lower(statusName.empty() ? statusProperty.at("select").at("name").as_string() : statusName);
    const auto priority = portus::to_lower(property(page, {"Priority", "優先度"}).at("select").at("name").as_string());
    const auto has = [](const std::string& text, std::initializer_list<const char*> parts) {
        return std::ranges::any_of(parts, [&](const char* part) { return text.contains(part); });
    };
    return Json::object({
        {"externalId", page.at("id")}, {"externalUrl", textOrNull(page.at("url"))},
        {"title", title.empty() ? "Untitled" : title}, {"description", description.empty() ? Json() : Json(description)},
        {"status", has(status, {"done", "complete", "closed"}) ? "closed" : has(status, {"review"}) ? "review"
            : has(status, {"progress", "wip"}) ? "in_progress" : "open"},
        {"priority", has(priority, {"critical", "urgent"}) ? "critical" : has(priority, {"high"}) ? "high"
            : has(priority, {"low"}) ? "low" : "medium"},
        {"assignees", names(property(page, {"Assignee", "担当者"}).at("people"))},
        {"labels", names(property(page, {"Tags", "Labels", "ラベル"}).at("multi_select"))},
        {"dueDate", textOrNull(property(page, {"Due Date", "Due", "期限"}).at("date").at("start"))},
        {"milestoneExternalId", Json()}, {"milestoneName", Json()}, {"updatedAt", page.at("last_edited_time")}});
}

ExternalTasks fetchExternalTasks(const Project& project, const Outside& outside) {
    if (project.source == "github") return fetchGitHub(openGitHub(project, outside.services), outside);
    if (project.source == "notion") return fetchNotion(openNotion(project, outside.services), outside);
    throw ExternalError("未対応のソースです: " + project.source);
}

std::vector<std::string> githubLabels(const Json& labels, std::string_view status, std::string_view priority) {
    std::vector<std::string> kept;
    // GitHub has no status or priority of its own, so the labels taskFromIssue reads are kept in step.
    for (const auto& label : labels.items())
        if (!oneOf(label.as_string(), {"in-progress", "wip", "in-review", "review", "critical", "P0", "high", "P1", "low", "P3"}))
            kept.push_back(label.as_string());
    if (status == "in_progress") kept.emplace_back("in-progress");
    if (status == "review") kept.emplace_back("in-review");
    if (priority != "medium") kept.emplace_back(priority);
    return kept;
}

Json writeBack(const Project& project, const Json& task, const Outside& outside) {
    auto local = pmTrackedTask(task);
    const auto& externalId = task.at("externalId").as_string();
    portus::FetchRequest request;
    request.method = "PATCH";
    if (project.source == "github") {
        const auto config = openGitHub(project, outside.services);
        const auto& status = local.at("status").as_string();
        auto labels = Json::array();
        for (auto& label : githubLabels(local.at("labels"), status, local.at("priority").as_string())) labels.push_back(std::move(label));
        local.set("labels", std::move(labels));
        auto body = Json::object({{"title", local.at("title")}});
        if (local.at("description").is_string()) body.set("body", local.at("description"));
        body.set("state", status == "closed" ? "closed" : "open");
        body.set("labels", local.at("labels"));
        body.set("assignees", local.at("assignees"));
        int milestone = 0;
        const auto& stored = local.at("milestoneExternalId").as_string();
        const auto number = std::from_chars(stored.data(), stored.data() + stored.size(), milestone);
        body.set("milestone", number.ec == std::errc{} ? Json(milestone) : Json());
        request.headers = {{"Authorization", "Bearer " + config.token}, {"Content-Type", "application/json"}, {"Accept", githubAccept}};
        request.body = body.dump();
        const auto response = send(outside, apiOrigin(outside.services, "ACTIO_PM_GITHUB_API_URL", "https://api.github.com"),
                                   issuesPath(config) + "/issues/" + externalId, std::move(request));
        if (!response.ok()) throw ExternalError("GitHub API error on update: " + statusLine(response.status));
        return local;
    }
    if (project.source == "notion") {
        const auto config = openNotion(project, outside.services);
        auto properties = Json::object();
        if (const auto& title = local.at("title"); !title.as_string().empty())
            properties.set("Name", Json::object({{"title", Json::array({
                Json::object({{"text", Json::object({{"content", title}})}})})}}));
        properties.set("Status", Json::object({{"status", Json::object({{"name", local.at("status")}})}}));
        request.headers = notionHeaders(config);
        request.body = Json::object({{"properties", std::move(properties)}}).dump();
        const auto response = send(outside, notionOrigin(outside.services), "/v1/pages/" + externalId, std::move(request));
        if (!response.ok()) throw ExternalError("Notion API error on update: " + statusLine(response.status));
        return local;
    }
    throw ExternalError("未対応のソースです: " + project.source);
}

Json Commit::json() const { return Json::object({{"hash", hash}, {"message", message}, {"author", author}, {"date", date}}); }

std::vector<Commit> searchIssueCommits(const GitHubConfig& config, const Outside& outside, std::string_view issue) {
    const std::string mention = "#" + std::string(issue);
    const auto query = escaped("repo:" + config.owner + '/' + config.repo + " \"" + mention + '"');
    const auto data = githubGet(config, outside, "/search/commits?q=" + query + "&sort=committer-date&order=desc&per_page="
        + std::to_string(maxCommits), "application/vnd.github+json");
    // GitHub searches by word, so #12 also finds #123.
    const auto mentions = [&](const std::string& message) {
        for (auto at = message.find(mention); at != std::string::npos; at = message.find(mention, at + 1)) {
            const auto next = at + mention.size();
            if (next == message.size() || message[next] < '0' || message[next] > '9') return true;
        }
        return false;
    };
    std::vector<Commit> commits;
    for (const auto& item : listOf(data.at("items"), "GitHub")) {
        const auto& commit = item.at("commit");
        const auto& message = commit.at("message").as_string();
        if (mentions(message))
            commits.push_back({item.at("sha").as_string(), message.substr(0, message.find('\n')),
                               commit.at("author").at("name").as_string(), commit.at("author").at("date").as_string()});
    }
    return commits;
}

std::vector<std::string> fetchCommitFiles(const GitHubConfig& config, const Outside& outside, std::string_view sha) {
    const auto data = githubGet(config, outside, repoPath(config) + "/commits/" + escaped(sha), "application/vnd.github+json");
    std::vector<std::string> files;
    for (const auto& file : data.at("files").items()) files.push_back(file.at("filename").as_string());
    return files;
}

std::optional<std::vector<std::string>> fetchRepositoryFiles(const GitHubConfig& config, const Outside& outside) {
    constexpr auto accept = "application/vnd.github+json";
    const auto repository = githubGet(config, outside, repoPath(config), accept);
    const auto tree = githubGet(config, outside, repoPath(config) + "/git/trees/"
        + escaped(repository.at("default_branch").as_string()) + "?recursive=1", accept);
    if (truthy(tree.at("truncated"))) return std::nullopt;
    std::vector<std::string> files;
    for (const auto& entry : tree.at("tree").items())
        if (entry.at("type") == Json("blob")) files.push_back(entry.at("path").as_string());
    return files;
}
}
