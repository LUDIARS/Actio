// Domain: project-management
// What leaves the process: addresses, redirects, tokens, and the model's answer.
#include "external.hpp"
#include "merge.hpp"
#include "pm_token_box.hpp"
#include "support.hpp"
#include "task_input.hpp"

#include <algorithm>
#include <chrono>
#include <functional>
#include <map>

namespace {
using namespace actio::pm;
using portus::Json;
constexpr auto key = "unit-fixture-key-of-32-characters!";
constexpr auto secret = "unit-fixture-token";

struct Fixture {
    std::shared_ptr<actio::Services> services = actio::makeServices(true, {});
    std::vector<std::string> urls;
    std::map<std::string, std::string> settings{{"ACTIO_CONFIG_KEY", key}};
    Project project{.id = "p", .source = "github"};
    std::chrono::milliseconds limit = std::chrono::minutes(1);

    explicit Fixture(std::function<portus::FetchResponse(const std::string&, const portus::FetchRequest&)> answer) {
        project.sourceConfig = Json::object({{"owner", "o"}, {"repo", "r"}, {"token", actio::sealPmToken(secret, key)}});
        services->setting = [this](const std::string& name) { return settings.contains(name) ? settings.at(name) : std::string(); };
        services->fetch = [this, answer = std::move(answer)](const std::string& url, const portus::FetchRequest& request) {
            urls.push_back(url);
            require(portus::Json(url).dump().find(secret) == std::string::npos, "token in a URL");
            return answer(url, request);
        };
    }
    std::string error() { return failure([&] { fetchExternalTasks(project, Outside(*services, limit)); }); }
};

portus::FetchResponse redirect(const char* location) {
    portus::FetchResponse response{301, {}, ""};
    response.headers.add("Location", location);
    return response;
}

void checkGitHub() {
    Fixture f([](const std::string& url, const portus::FetchRequest& request) {
        require(request.headers.front() == std::pair<std::string, std::string>{"Authorization", std::string("Bearer ") + secret},
            "stored token not opened");
        require(std::ranges::find(request.headers, std::pair<std::string, std::string>{"User-Agent", "Actio"}) != request.headers.end(),
            "GitHub refuses requests without a User-Agent");
        if (url.contains("/repos/o/r/issues")) return redirect("https://api.github.com/repositories/1/issues");
        return portus::FetchResponse{200, {}, "[]"};
    });
    require(f.error().empty() && f.urls.at(1) == "https://api.github.com/repositories/1/issues", "renamed repository not followed");

    Fixture elsewhere([](const std::string&, const portus::FetchRequest&) { return redirect("https://example.com/issues"); });
    require(elsewhere.error() == "fetch failed" && elsewhere.urls.size() == 1, "token followed a redirect to another host");
    Fixture loop([](const std::string&, const portus::FetchRequest&) { return redirect("/again"); });
    require(loop.error() == "fetch failed" && loop.urls.size() == 5, "endless redirect followed");
    Fixture denied([](const std::string&, const portus::FetchRequest&) { return portus::FetchResponse{404, {}, "{}"}; });
    require(denied.error() == "GitHub API error: 404 Not Found", "status line differs");
    Fixture slow([](const std::string&, const portus::FetchRequest&) -> portus::FetchResponse { throw portus::FetchError("timeout"); });
    require(slow.error() == "The operation was aborted due to timeout", "timeout message differs");
    Fixture broken([](const std::string&, const portus::FetchRequest&) { return portus::FetchResponse{200, {}, "<html>"}; });
    require(broken.error().contains("not JSON"), "HTML accepted");
    broken.settings["ACTIO_CONFIG_KEY"] = "another-fixture-key-of-32-characters";
    require(broken.error() == "Unsupported state or unable to authenticate data", "wrong key opened the token");
    broken.settings.clear();
    require(broken.error().contains("ACTIO_CONFIG_KEY"), "missing key not named");
}

void checkLimits() {
    int longest = 0;
    Fixture f([&](const std::string& url, const portus::FetchRequest& request) {
        longest = std::max(longest, request.timeout_ms);
        if (url.contains("/milestones") && url.ends_with("&page=2")) return portus::FetchResponse{200, {}, "[]"};
        auto items = Json::array();
        const int count = url.contains("/milestones") || url.ends_with("&page=1") ? 100 : 1;
        for (int i = 0; i < count; ++i) items.push_back(Json::object({{"number", i}, {"title", "t"}, {"state", "open"}}));
        return portus::FetchResponse{200, {}, items.dump()};
    });
    const auto read = fetchExternalTasks(f.project, Outside(*f.services, f.limit));
    require(read.tasks.size() == 101 && read.milestones.size() == 100, "a later page was not read");
    require(longest == 30'000, "one request may wait longer than the limit for one request");
    longest = 0;
    f.limit = std::chrono::seconds(5);
    require(f.error().empty() && longest > 0 && longest <= 5'000, "a request may outlive the whole read");
    f.urls.clear();
    f.limit = {};
    require(f.error().contains("上限に達しました") && f.urls.empty(), "asked after the time had run out");

    Fixture endless([](const std::string&, const portus::FetchRequest&) {
        auto items = Json::array();
        for (int i = 0; i < 100; ++i) items.push_back(Json::object({{"number", i}, {"title", "t"}, {"state", "open"}}));
        return portus::FetchResponse{200, {}, items.dump()};
    });
    require(endless.error().contains("上限 (10000 件)") && endless.urls.size() == 100, "an endless list was followed");
}

void checkOrigin() {
    Fixture f([](const std::string&, const portus::FetchRequest&) { return portus::FetchResponse{200, {}, "[]"}; });
    f.settings["ACTIO_PM_GITHUB_API_URL"] = "http://127.0.0.1:1234";
    require(f.error().empty() && f.urls.front().starts_with("http://127.0.0.1:1234/repos/"), "mock address ignored");
    for (const auto* url : {"http://example.com", "https://127.0.0.1:1234", "http://127.0.0.1.example.com", "http://u@127.0.0.1:1234", "http://127.0.0.1:1234/x"}) {
        f.urls.clear();
        f.settings["ACTIO_PM_GITHUB_API_URL"] = url;
        require(!f.error().empty() && f.urls.empty(), "token sent to an address other than the mock");
    }
}

void checkMappings() {
    const auto labels = [](const char* json, const char* status, const char* priority) {
        auto result = Json::array();
        for (auto& label : githubLabels(Json::parse(json), status, priority)) result.push_back(std::move(label));
        return result;
    };
    same(labels(R"(["ui","wip","P1"])", "review", "low"), Json::array({"ui", "in-review", "low"}), "labels differ");
    same(labels(R"(["ui","in-progress","critical"])", "open", "medium"), Json::array({"ui"}), "labels differ");
}

void checkModel() {
    const std::vector<std::string> fields{"description", "status"};
    require(parseMerge(R"({"fields":{"status":"review","description":null},"reason":"r"})", fields).reason == "r", "valid merge refused");
    for (const auto* answer : {"", "[]", R"({"fields":{"status":"review"}})", R"({"fields":{"status":"done","description":"x"}})",
            R"({"fields":{"status":"review","description":"x","title":"勝手"}})", R"({"fields":{"status":"review","description":"x"},"reason":1})"})
        require(!failure([&] { parseMerge(answer, fields); }).empty(), "invalid merge accepted");

    Fixture f([](const std::string& url, const portus::FetchRequest& request) {
        require(url == "http://127.0.0.1:9/v1/chat/completions" && Json::parse(request.body).at("model") == Json("m"), "model request differs");
        return portus::FetchResponse{200, {}, R"({"choices":[{"message":{"content":"answer"}}]})"};
    });
    require(!mergeConfigured(*f.services), "unconfigured model used");
    f.settings.insert({{"ACTIO_INTAKE_LLM_URL", "http://127.0.0.1:9/v1/"}, {"ACTIO_INTAKE_LLM_MODEL", "m"}, {"ACTIO_INTAKE_LLM_KEY", secret}});
    require(mergeConfigured(*f.services) && askModel(*f.services, "{}") == "answer", "model answer differs");
    for (const auto* url : {"ftp://host", "http://u:p@host", "http://host?x=1", "http://host#x", "host"}) {
        f.settings["ACTIO_INTAKE_LLM_URL"] = url;
        require(!failure([&] { askModel(*f.services, "{}"); }).empty() && f.urls.size() == 1, "invalid model address called");
    }
}

void checkTaskInput() {
    const auto input = parseTaskInput(R"({"title":"t","estimatedHours":0,"dueDate":"2027-01-01","extra":1})");
    require(input.issues.items().empty() && !input.patch.find("extra"), "unknown field stored");
    same(parseTaskInput(R"({"labels":[1,"x"],"title":""})").issues, Json::array({"title", "labels.0"}), "issue paths differ");
}
}

int main() { return runChecks(checkGitHub, checkLimits, checkOrigin, checkMappings, checkModel, checkTaskInput); }
