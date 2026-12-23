#include "actio/area.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include "actio/local_access.hpp"
#include "actio/local_owner.hpp"
#include "portus/env.hpp"
#include "portus/util.hpp"
#include "protocol.hpp"

namespace actio {
namespace {
using portus::Json;

// The candidate's identity until Cernere and Cloudflare Access are migrated: the direct loopback owner only.
class LoopbackIdentity final : public Identity {
public:
    explicit LoopbackIdentity(bool enabled) : enabled_(enabled) {}
    Principal resolve(const portus::RequestContext& request) override {
        if (!enabled_) return {};
        if (!allowsLocalOwner(request)) throw HttpReject(403, "local_access_required");
        return {std::string(local_owner_id), "Local user", "", "general", Access::Loopback};
    }

private:
    const bool enabled_;
};

// Node's placeholder for an unreachable Cernere (src/auth/user-info.ts).
class PlaceholderUsers final : public UserDirectory {
public:
    User find(std::string_view id) override {
        const std::string value(id);
        return {value, "user-" + value.substr(0, 8), value + "@unknown.local", "general"};
    }
};

// The same JSON lines Node appends (src/activity-logger.ts), so both backends can read one file.
class ActivityFile final : public ActivityLog {
public:
    void write(std::string_view user, std::string_view name, std::string_view action,
               std::string_view detail) override {
        const std::lock_guard lock(mutex_);
        std::error_code ignored;
        std::filesystem::create_directories(path_.parent_path(), ignored);
        std::ofstream(path_, std::ios::app | std::ios::binary) << Json::object({
            {"timestamp", portus::iso_time(portus::now_ms())}, {"userId", user}, {"userName", name},
            {"action", action}, {"detail", detail}}).dump() << '\n';
    }

    Json recent(std::size_t limit) override {
        const std::lock_guard lock(mutex_);
        std::vector<std::string> lines;
        std::ifstream file(path_, std::ios::binary);
        for (std::string line; std::getline(file, line);) lines.push_back(std::move(line));
        auto entries = Json::array();
        for (auto line = lines.rbegin(); line != lines.rend() && entries.items().size() < limit; ++line) {
            try {
                entries.push_back(Json::parse(*line));
            } catch (const portus::JsonError&) {
                // Node skips damaged lines too.
            }
        }
        return entries;
    }

private:
    const std::filesystem::path path_ = std::filesystem::path("logs") / "activity.log";
    std::mutex mutex_;
};
}

void Push::connect(Sink sink) {
    const std::lock_guard lock(mutex_);
    sink_ = std::move(sink);
}

void Push::notify(std::vector<std::string> users, std::string_view event, Json payload) const {
    const std::lock_guard lock(mutex_);
    if (sink_ && !users.empty())
        sink_(std::move(users), wsNotification(event, std::move(payload), portus::now_ms()));
}

bool Services::defer(std::string name, std::chrono::milliseconds timeout, std::function<void(Call&)> work) {
    // Weak, so a queued task never keeps the services alive past shutdown.
    return deferred_ && deferred_->submit([owner = weak_from_this(), name = std::move(name), timeout, work = std::move(work)] {
        const auto services = owner.lock();
        if (!services) return;
        try {
            Call call(*services, Principal{}, std::chrono::steady_clock::now() + timeout);
            work(call);
        } catch (const std::exception& error) {
            std::fprintf(stderr, "[deferred] %s failed: %s\n", name.c_str(), error.what());
        }
    });
}

std::shared_ptr<Services> makeServices(bool localMode, std::shared_ptr<portus::DbPool> pool) {
    auto services = std::make_shared<Services>();
    services->localMode = localMode;
    services->pool = std::move(pool);
    services->setting = [](const std::string& key) { return portus::get_env(key.c_str()); };
    services->fetch = [stop = services->stopFlag()](const std::string& url, const portus::FetchRequest& request) {
        if (request.cancel) return portus::fetch(url, request);
        auto stoppable = request;
        stoppable.cancel = stop;
        return portus::fetch(url, stoppable);
    };
    services->identity = std::make_shared<LoopbackIdentity>(localMode);
    services->users = std::make_shared<PlaceholderUsers>();
    services->activity = std::make_shared<ActivityFile>();
    services->push = std::make_shared<Push>();
    services->fields = std::make_shared<IssueFields>();
    services->comments = std::make_shared<CommentEvents>();
    return services;
}
}
