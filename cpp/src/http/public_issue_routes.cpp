// Domain: external-modules
#include "actio/public_issues.hpp"
#include <chrono>
#include <map>
#include <mutex>
#include "lorica/input_budget.hpp"
#include "public_issue_tasks.hpp"
#include "public_issue_view.hpp"

namespace actio {
namespace {
using portus::Json;
using portus::DbDeadline;
using portus::RequestContext;
constexpr std::string_view publicPath = "/api/public/issues";

portus::Reply noStore(const Json& body, int status = 200) {
    return portus::json(body, status, {{"Cache-Control", "no-store"}});
}

class PublicIssues {
public:
    PublicIssues(std::shared_ptr<portus::DbPool> pool, ConcordiaPublicGet get,
                 std::function<DbDeadline()> now) : pool_(std::move(pool)), get_(std::move(get)), now_(std::move(now)) {}

    portus::Reply read(const RequestContext& request) {
        // Portus normalizes repeated/trailing slashes and encoded segments when matching routes.
        // Exempt only the canonical path from authentication.
        if (request.path != publicPath) return noStore(Json::object({{"error", "not found"}}), 404);
        const auto* project = request.query.find("project");
        if (project && !isPublicIssueProject(project->as_string()))
            return noStore(Json::object({{"error", "project must be a project code"}}), 400);
        const auto deadline = now_() + std::chrono::seconds(8);
        const auto allowed = cached("/v1/projects/public-issues", deadline, [](const Json& payload) {
            if (!payload.at("projects").is_array() && !payload.at("codes").is_array()) return Json();
            return selectPublicProjects(payload, "");
        });
        auto projects = Json::array();
        const auto selected = selectPublicProjects(Json::object({{"codes", allowed}}),
            project ? project->as_string() : std::string_view{});
        if (selected.items().empty()) return noStore(Json::object({{"projects", projects}}));
        if (!pool_) return unavailable();
        lorica::input_budget output({portus::db_max_result_bytes, portus::db_max_rows, 0, 0});
        try {
            for (const auto& code : selected.items()) {
                const auto& name = code.as_string();
                auto reports = cached("/v1/bounty/public-reports?project=" + name, deadline,
                    [&](const Json& payload) { return publicBountyRows(payload, name); });
                auto connection = pool_->acquire(deadline);
                auto tasks = publicIssueTasks(*connection, deadline, name);
                auto bounty = Json::object({{"available", !reports.is_null()}});
                if (!reports.is_null()) {
                    attachPublicBountyStatuses(*connection, deadline, name, reports);
                    bounty.set("issues", std::move(reports));
                }
                auto section = Json::object({{"project", code}, {"issues", std::move(tasks)}, {"bounty", std::move(bounty)}});
                if (!output.consume(section.dump().size() + 1, 1, 0)) return unavailable();
                projects.push_back(std::move(section));
            }
        } catch (const portus::DbTimeout&) {
            return unavailable();
        } catch (const portus::DbDisconnected&) {
            return unavailable();
        }
        return noStore(Json::object({{"projects", std::move(projects)}}));
    }

private:
    struct CacheEntry { Json value; DbDeadline expires; };
    std::shared_ptr<portus::DbPool> pool_;
    ConcordiaPublicGet get_;
    std::function<DbDeadline()> now_;
    std::mutex mutex_;
    std::map<std::string, CacheEntry, std::less<>> cache_;

    static portus::Reply unavailable() {
        return noStore(Json::object({{"error", "Database unavailable"}}), 503);
    }

    template<class Parse>
    Json cached(const std::string& path, DbDeadline deadline, Parse parse) {
        {
            const std::lock_guard lock(mutex_);
            const auto found = cache_.find(path);
            if (found != cache_.end() && found->second.expires > now_()) return found->second.value;
        }
        const auto started = now_();
        auto result = get_ && deadline > started ? parse(get_(path, deadline)) : Json();
        if (!result.is_null()) {
            const std::lock_guard lock(mutex_);
            const auto expires = started + std::chrono::seconds(60);
            const auto found = cache_.find(path);
            if (found != cache_.end() && found->second.expires >= expires) return found->second.value;
            std::erase_if(cache_, [&](const auto& entry) { return entry.second.expires <= started; });
            if (cache_.size() < 32) cache_.insert_or_assign(path, CacheEntry{result, expires});
        }
        return result;
    }
};
}

void addPublicIssueRoutes(portus::HttpServerOptions& options, std::shared_ptr<portus::DbPool> pool,
                          ConcordiaPublicGet get, std::function<DbDeadline()> now) {
    auto issues = std::make_shared<PublicIssues>(std::move(pool), std::move(get), std::move(now));
    for (const auto* method : {"GET", "HEAD"}) {
        options.routes.emplace_back(method, std::string(publicPath),
            [issues](RequestContext& request) { return issues->read(request); });
    }
    for (const auto* method : {"POST", "PUT", "PATCH", "DELETE", "OPTIONS", "CONNECT", "TRACE"}) {
        options.routes.emplace_back(method, std::string(publicPath), [](RequestContext&) {
            return portus::json(Json::object({{"error", "method_not_allowed"}}), 405,
                {{"Allow", "GET, HEAD"}, {"Cache-Control", "no-store"}});
        });
    }
}
}
