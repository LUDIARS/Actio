// Domain: project-management
#include "evidence.hpp"
#include <algorithm>
#include <map>
#include <set>
#include "actio/log.hpp"
#include "pm_resource_read.hpp"
#include "pm_task_validation_write.hpp"
#include "portus/id.hpp"
#include "portus/util.hpp"
#include "text.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:8d22448b */
#include "contracts/pm_match_tests_contract.hpp" /* augur-inject:contract-predicate:d0da5217 */

namespace actio::pm {
namespace {
using portus::Json;

// Where /\.(test|spec)\.[^./]+$/ matches, or npos.
std::size_t testSuffix(std::string_view path) {
    const auto extension = path.rfind('.');
    if (extension == std::string_view::npos || extension + 1 == path.size() || path.substr(extension).contains('/'))
        return std::string_view::npos;
    const auto stem = path.substr(0, extension);
    return stem.ends_with(".test") || stem.ends_with(".spec") ? extension - 5 : std::string_view::npos;
}

bool testFile(std::string_view path) {
    return testSuffix(path) != std::string_view::npos || path.starts_with("__tests__/") || path.contains("/__tests__/");
}

std::string stem(std::string_view path) {
    auto name = path.substr(path.rfind('/') + 1);
    name = name.substr(0, testSuffix(name));
    if (const auto dot = name.rfind('.'); dot != std::string_view::npos && dot + 1 < name.size()) name = name.substr(0, dot);
    return std::string(name);
}

struct Utf16Order { bool operator()(const std::string& a, const std::string& b) const { return utf16Less(a, b); } };
using SortedTexts = std::set<std::string, Utf16Order>;
}

TestMatch matchTests(const std::vector<std::string>& affected, const std::optional<std::vector<std::string>>& repository) { return ::augur::invoke_observed(::augur::ContractSpec{"C-173", "4166c540", "areas/pm/evidence.cpp:41"}, actio::contracts::pm_match_tests, [&]() -> TestMatch { /* augur-inject:contract-wrap:4166c540 */
    SortedTexts matched;
    std::set<std::string> sources;
    for (const auto& path : affected) {
        if (testFile(path)) matched.insert(path);
        else sources.insert(stem(path));
    }
    if (repository)
        for (const auto& path : *repository)
            if (testFile(path) && sources.contains(stem(path))) matched.insert(path);
    TestMatch result{{matched.begin(), matched.end()}, "unknown"};
    // Without a file list, no changed test does not mean that there is none.
    if (!affected.empty()) result.coverage = !result.files.empty() ? "found" : repository ? "missing" : "unknown";
    return result;
}, affected, repository); /* augur-inject:contract-end:4166c540 */ }

Evidence collectEvidence(const Project& project, const std::string& externalId, const Services& services) {
    Evidence evidence;
    if (project.source != "github") {
        evidence.error = "このソースは関連コミットの取得に対応していません";
        return evidence;
    }
    const auto config = openGitHub(project, services);
    const Outside outside(services, std::chrono::seconds(60));
    try {
        SortedTexts files;
        for (const auto& commit : searchIssueCommits(config, outside, externalId)) {
            evidence.commits.push_back(commit.json());
            for (auto& file : fetchCommitFiles(config, outside, commit.hash)) files.insert(std::move(file));
        }
        evidence.affected.assign(files.begin(), files.end());
        evidence.tests = matchTests(evidence.affected,
            files.empty() ? std::nullopt : fetchRepositoryFiles(config, outside));
        return evidence;
    } catch (const portus::FetchCancelled&) {
        throw;
    } catch (const std::exception& error) {
        Evidence failed;
        failed.error = error.what();
        return failed;
    }
}

void recordReview(Database& database, const Project& project, const std::string& id) {
    const auto task = readPmTask(database.connection(), Database::deadline(), id);
    if (task.is_null()) return;
    database.release();
    const auto evidence = collectEvidence(project, task.at("externalId").as_string(), database.services);
    const auto now = portus::iso_time(portus::now_ms());
    const auto content = scorePmTask(task, now);
    auto issues = content.at("issues");
    if (!evidence.error.is_null())
        issues.push_back(Json::object({{"type", "related_commits_unavailable"}, {"message", evidence.error}, {"severity", "info"}}));
    auto tests = Json::array();
    for (const auto& file : evidence.tests.files) tests.push_back(file);
    const auto row = portus::uuidv4();
    const auto score = content.at("score").dump(), problems = issues.dump(), suggestions = content.at("suggestions").dump(),
        commits = evidence.commits.dump(), files = tests.dump();
    database.query(R"sql(
        INSERT INTO pm_task_validations (id, task_id, score, issues, suggestions, related_commits, test_files, validated_at)
        VALUES ($1, $2, $3::integer, $4::jsonb, $5::jsonb, $6::jsonb, $7::jsonb, $8)
        )sql", {row, id, score, problems, suggestions, commits, files, now}, 0);
}

void reviewLater(Services& services, Project project, std::vector<std::string> tasks) {
    const bool queued = services.defer("pm-review", std::chrono::minutes(15),
        [project = std::move(project), tasks = std::move(tasks)](Call& call) {
            try {
                Database database(call.services);
                for (const auto& task : tasks) recordReview(database, project, task);
            } catch (const std::exception& error) {
                logWarn(std::string("[pm] ステータス変更時検証に失敗しました: ") + error.what());
            }
        });
    if (!queued) logWarn("[pm] ステータス変更時検証を受け付けられませんでした");
}
}
