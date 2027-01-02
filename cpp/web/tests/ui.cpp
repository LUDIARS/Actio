// actio_ui_test <public> <cases.js>: runs the cases in a browser of this machine without a window, next to the files
// of cpp/web/public.
// ACTIO_BROWSER names the browser (Chromium, Chrome or Edge). Without one the test reports itself as skipped (77).
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <memory>
#include <mutex>
#include <stdexcept>
#include "portus/env.hpp"
#include "portus/http.hpp"
#include "portus/id.hpp"
#include "portus/json.hpp"
#include "declarations.hpp"
#include "process.hpp"
#include "routing.hpp"
#ifndef _WIN32
#include <unistd.h>
#endif

namespace {
namespace fs = std::filesystem;

std::string read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot read " + path.string());
    return {std::istreambuf_iterator<char>(file), {}};
}

fs::path browser() {
    if (const auto named = portus::get_env("ACTIO_BROWSER"); !named.empty()) return named;
    for (const char* path : {"C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe", "C:/Program Files/Google/Chrome/Application/chrome.exe",
             "/usr/bin/chromium", "/usr/bin/google-chrome", "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"}) {
        std::error_code unreadable;
        if (fs::exists(path, unreadable)) return path;
    }
    return {};
}

struct Folder {
    fs::path path = fs::temp_directory_path() / ("actio-ui-" + portus::uuidv4());
    Folder() { fs::create_directories(path); }
    ~Folder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
};

// The server's side: two scripts, an empty page for anything else, and the place where the result arrives.
class Site {
public:
    Site(const fs::path& files, std::string cases) {
        portus::HttpServerOptions options;
        options.routes.emplace_back("GET", "/ui_test.js", [cases = std::move(cases)](portus::RequestContext&) {
            return portus::Reply(200, cases, {{"Content-Type", "text/javascript; charset=utf-8"}});
        });
        options.routes.emplace_back("GET", "/", [](portus::RequestContext&) {
            return portus::html("<!DOCTYPE html><html lang=\"ja\"><title>ui.js</title><body><script src=\"/ui_test.js\"></script></body></html>");
        });
        options.routes.emplace_back("GET", std::string(actio::web::declarations_path), [files](portus::RequestContext&) {
            const auto all = actio::web::readDeclarations(files / "ui");
            return portus::Reply(all.status, all.body, {{"Content-Type", "application/json; charset=utf-8"}});
        });
        options.routes.emplace_back("GET", "/{rest:*}", [files](portus::RequestContext& request) {
            if (const auto found = actio::web::resolveStaticPath(files, request.path))
                return portus::Reply(200, read(found->file), {{"Content-Type", std::string(actio::web::contentTypeOf(found->file))}});
            return portus::html("<!DOCTYPE html><html lang=\"ja\"><title>page</title><body></body></html>");
        });
        options.routes.emplace_back("POST", "/result", [this](portus::RequestContext& request) {
            std::call_once(told_, [&] { result_.set_value(request.body); });
            return portus::html("");
        });
        server_ = std::make_unique<portus::HttpServer>(loop_.loop(), std::move(options));
        address = "http://127.0.0.1:" + std::to_string(server_->listen(0)) + '/';
    }
    ~Site() { server_->close(); }
    std::string address;
    std::future<std::string> result() { return result_.get_future(); }

private:
    portus::LoopThread loop_;
    std::once_flag told_;
    std::promise<std::string> result_;
    std::unique_ptr<portus::HttpServer> server_;
};

int run(const fs::path& files, const fs::path& cases) {
    const auto program = browser();
    if (program.empty()) {
        std::puts("skipped: no browser. Name one in ACTIO_BROWSER.");
        return 77;
    }
    Site site(files, read(cases));
    auto told = site.result();
    const Folder folder;
    const auto home = folder.path.string();
    std::vector<std::string> arguments{"--headless=new", "--disable-gpu", "--no-first-run", "--disable-background-networking", "--disable-component-update",
        "--disable-sync", "--no-proxy-server", "--user-data-dir=" + (folder.path / "profile").string()};
#ifndef _WIN32
    // The browser refuses to run its sandbox as root, which is what a container has.
    if (geteuid() == 0) arguments.push_back("--no-sandbox");
#endif
    arguments.push_back(site.address);
    actio::replay::Process process(program, arguments, folder.path, "browser.log", {{"HOME", home}, {"TEMP", home}, {"TMP", home}, {"LOCALAPPDATA", home}, {"USERPROFILE", home}});
    const bool answered = told.wait_for(std::chrono::seconds(90)) == std::future_status::ready;
    process.kill();
    if (!answered) throw std::runtime_error("the browser gave no result:\n" + read(folder.path / "browser.log"));
    const auto result = portus::Json::parse(told.get());
    for (const auto& failure : result.at("failures").items()) std::fprintf(stderr, "%s\n", failure.as_string().c_str());
    std::printf("%s cases, %zu failed\n", result.at("cases").dump().c_str(), result.at("failures").items().size());
    return result.at("failures").items().empty() && result.at("cases").as_number() > 0 ? 0 : 1;
}
}

int main(int count, char** given) {
    try {
        if (count != 3) throw std::runtime_error("usage: actio_ui_test <public> <cases.js>");
        return run(given[1], given[2]);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "ui: %s\n", error.what());
        return 1;
    }
}
