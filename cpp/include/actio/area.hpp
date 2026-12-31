// Domain: service-runtime
#pragma once
// The seam every migrated area plugs into. An area lives in cpp/areas/<name>/ and defines
// `void register_<name>(actio::Area& area)` in register.cpp; CMake finds it, so adding routes never
// touches main.cpp, CMakeLists.txt or another area's files. See cpp/areas/README.md.
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include "actio/comment_events.hpp"
#include "actio/delegation.hpp"
#include "actio/issue_fields.hpp"
#include "portus/db.hpp"
#include "portus/http.hpp"
#include "portus/net.hpp"
#include "portus/thread_pool.hpp"

namespace actio {
// How the request reached Actio. Loopback and CfAccess are the local owner; Token is a Cernere login; Service is another
// LUDIARS service that the service link has proved.
enum class Access { Anonymous, Loopback, CfAccess, Token, Service };

// A service is `service:<name>`, apart from people and from AI members. It sits in team_members under that ID.
inline constexpr std::string_view service_id_prefix = "service:";
inline bool isServiceId(std::string_view id) { return id.starts_with(service_id_prefix); }

// The key of request.state under which the service link names the caller it has proved. Nothing a client sends gets there.
inline constexpr const char* service_caller_state = "serviceCaller";

struct Principal {
    std::string id = "anonymous";
    std::string name;
    std::string email;
    std::string role = "general";
    Access access = Access::Anonymous;

    bool anonymous() const { return access == Access::Anonymous; }
    // The person at this PC. Only the verified access path decides this, never a claimed ID.
    bool localOwner() const { return access == Access::Loopback || access == Access::CfAccess; }
};

// A rejection with a complete JSON body. Use WriteError (write_input.hpp) for a plain {"error": message}.
// Too many HTTP requests already wait for other services, so this one was not sent. It says nothing about the service:
// never record it as the service's failure. The caller gets 503 when the route answers with an error.
class OutboundBusy : public portus::FetchError {
public:
    OutboundBusy() : FetchError("too many requests are waiting for other services") {}
};

class HttpReject : public std::runtime_error {
public:
    HttpReject(int status, portus::Json body)
        : std::runtime_error("request rejected"), status(status), body(std::move(body)) {}
    HttpReject(int status, const char* error)
        : HttpReject(status, portus::Json::object({{"error", error}})) {}
    HttpReject(int status, const std::string& error) : HttpReject(status, error.c_str()) {}
    const int status;
    const portus::Json body;
};

// Replaceable services. The defaults keep the candidate's current behaviour, so an area can be written
// and tested before the owner of a service has finished it.
class Identity {
public:
    virtual ~Identity() = default;
    // Identify the caller. Throws HttpReject when the request may not enter at all.
    virtual Principal resolve(const portus::RequestContext& request) = 0;
};

class UserDirectory {
public:
    struct User { std::string id, name, email, role; };
    virtual ~UserDirectory() = default;
    // Personal data comes from Cernere at display time and is never written to the Actio database.
    virtual User find(std::string_view id) = 0;
};

class ActivityLog {
public:
    virtual ~ActivityLog() = default;
    virtual void write(std::string_view user, std::string_view name, std::string_view action,
                       std::string_view detail) = 0;
    // Newest first, as GET /api/admin/activity-logs returns them.
    virtual portus::Json recent(std::size_t limit) = 0;
};

// Pushes `notification` frames to every WebSocket session of the given users. Callable from any thread.
// Thread-safety: thread-safe
class Push {
public:
    using Sink = std::function<void(std::vector<std::string> users, portus::Json message)>;
    void connect(Sink sink);
    void notify(std::vector<std::string> users, std::string_view event, portus::Json payload) const;

private:
    mutable std::mutex mutex_;
    Sink sink_;
};

using Setting = std::function<std::string(const std::string& key)>;
using Fetch = std::function<portus::FetchResponse(const std::string& url, const portus::FetchRequest& request)>;

class Call;
namespace platform { class SettingsSource; }

struct Services : std::enable_shared_from_this<Services> {
    bool localMode = false;
    // Opens a pool for a DATABASE_URL. assembleApp uses it after the areas registered, so a replaced
    // `setting` also decides the database.
    std::function<std::shared_ptr<portus::DbPool>(std::string url)> openPool;
    std::shared_ptr<portus::DbPool> pool;
    // Empty when unset. Never put a value into a log, an error body or a contract observation.
    Setting setting;
    // Where `setting` reads from once platform::installSettings ran.
    std::shared_ptr<platform::SettingsSource> settings;
    // Every outbound request goes through here so tests can replace it.
    Fetch fetch;
    std::shared_ptr<Identity> identity;
    std::shared_ptr<UserDirectory> users;
    std::shared_ptr<ActivityLog> activity;
    std::shared_ptr<Push> push;
    std::shared_ptr<IssueFields> fields;
    std::shared_ptr<CommentEvents> comments;
    // Empty unless the service link reaches Concordia. main sets it before anything runs.
    std::shared_ptr<DelegationDesk> delegations;
    // Whether the local owner's row is known to exist, so that later calls skip the insert.
    std::atomic<bool> ownerProvisioned{false};

    // Run work after the answer has gone out, as Node's `void work()`. Failures are logged and never reach
    // the caller. One thread serves the queue in order; returns false when 256 entries are already waiting.
    bool defer(std::string name, std::chrono::milliseconds timeout, std::function<void(Call&)> work);

    // The process is ending: the default `fetch` ends with portus::FetchCancelled instead of waiting for a silent
    // peer, unless the request carries its own cancel flag, and no periodic job starts again.
    void stop() { *stopping_ = true; }
    bool stopping() const { return *stopping_; }
    portus::FetchCancelFlag stopFlag() const { return stopping_; }
    // Wait for the deferred work accepted so far and take no more. Running work keeps the services alive, so letting
    // go of them does not wait for it. Call while still holding them, once nothing calls defer() any more.
    void finish() { deferred_.reset(); }

private:
    const std::shared_ptr<std::atomic<bool>> stopping_ = std::make_shared<std::atomic<bool>>(false);
    std::optional<portus::ThreadPool> deferred_{std::in_place, 1, 256};
};
// Defaults: process environment, portus::fetch, the direct loopback owner, placeholder names, logs/activity.log.
std::shared_ptr<Services> makeServices(bool localMode, std::shared_ptr<portus::DbPool> pool);

// What a route demands before its handler runs. Team checks need {teamId} in the path.
struct Guard {
    enum class Kind { Open, User, Role, TeamMember, TeamLeader };
    Kind kind = Kind::User;
    std::string role;

    static Guard open() { return {Kind::Open, {}}; }
    static Guard user() { return {Kind::User, {}}; }
    static Guard hasRole(std::string role) { return {Kind::Role, std::move(role)}; }
    static Guard teamMember() { return {Kind::TeamMember, {}}; }
    static Guard teamLeader() { return {Kind::TeamLeader, {}}; }
};

// One admitted request or command. The database lease is taken on first use and shared by the whole call.
class Call {
public:
    Call(Services& services, Principal principal, portus::DbDeadline deadline)
        : services(services), principal(std::move(principal)), deadline(deadline) {}

    portus::DbConnection& db();
    // Return the lease before slow outbound HTTP, then call db() again. Never inside a transaction.
    void releaseDb() { connection_.reset(); }
    Services& services;
    const Principal principal;
    const portus::DbDeadline deadline;
    // Set by the team guards: "leader", "member" or "admin".
    std::string teamRole;

private:
    std::unique_ptr<portus::DbConnection> connection_;
};

// One step of a periodic job with a deadline of its own, so that a slow peer never uses up the time of the steps after
// it. Return the job's own lease before the step takes one.
inline Call jobStep(Services& services, std::chrono::milliseconds timeout = std::chrono::seconds(60)) {
    return {services, Principal{}, std::chrono::steady_clock::now() + timeout};
}

class HttpCall : public Call {
public:
    HttpCall(Services& services, Principal principal, portus::DbDeadline deadline, portus::RequestContext& request)
        : Call(services, std::move(principal), deadline), request(request) {}

    // The JSON object body, parsed on first use so authorization and 404 answers come first, as in Node.
    // Broken JSON is 400 `invalid_json`, Node's answer for a plain `await c.req.json()`.
    const portus::Json& body();
    // For Node's `await c.req.json().catch(() => null)`: null when the body is not JSON, any JSON type otherwise.
    portus::Json bodyOrNull() const;
    // A path parameter. An embedded NUL reads as an empty string, which matches no row.
    std::string param(const std::string& name) const;
    portus::RequestContext& request;

private:
    std::optional<portus::Json> body_;
};

using HttpHandler = std::function<portus::Reply(HttpCall&)>;
using WsHandler = std::function<portus::Json(Call&, const portus::Json& payload)>;
using JobHandler = std::function<void(Call&)>;

struct RouteOptions {
    std::chrono::milliseconds timeout{8000};
    // Hono's bodyLimit for this route. Unset uses the server's 1 MiB.
    std::optional<std::size_t> maxBodyBytes;
};

struct WsCommand {
    std::string module;
    std::string action;
    // Empty admits every signed-in user; "admin" matches Node's requireRole.
    std::string role;
    WsHandler run;
    std::chrono::milliseconds timeout{8000};
};

struct Job {
    std::string name;
    std::chrono::milliseconds interval;
    JobHandler run;
    bool runAtStart = false;
    // The deadline of the Call each run receives.
    std::chrono::milliseconds timeout{60000};
};

// Collects one area's registrations.
class Area {
public:
    explicit Area(std::shared_ptr<Services> services) : services_(std::move(services)) {}

    void route(std::string method, std::string path, Guard guard, HttpHandler handler, RouteOptions options = {});
    void command(std::string module, std::string action, WsHandler handler, std::string role = {},
                 std::chrono::milliseconds timeout = std::chrono::seconds(8));
    // Periodic work. Never overlaps itself, has its own thread, and only runs when ACTIO_BACKGROUND_JOBS=1.
    void every(std::string name, std::chrono::milliseconds interval, JobHandler run, bool runAtStart = false,
               std::chrono::milliseconds timeout = std::chrono::seconds(60));
    // Once per start, after the server is assembled and whatever ACTIO_BACKGROUND_JOBS says. Shares the thread of
    // Services::defer.
    void atStart(std::string name, JobHandler run, std::chrono::milliseconds timeout = std::chrono::seconds(60));
    // Runs around every matched route, lower order outermost. See cpp/areas/README.md for the assigned orders.
    // After next() returns, request.state holds the caller's "userId" when an area route identified one.
    void middleware(int order, portus::Middleware middleware);
    // Last-resort access to server options such as allowed_hosts.
    void configure(std::function<void(portus::HttpServerOptions&)> change);
    // For handlers that must answer in a shape route() cannot express.
    void rawRoute(portus::RouteDef route);

    // Replace a service here, before any request is served.
    Services& services() { return *services_; }
    const std::shared_ptr<Services>& sharedServices() const { return services_; }

    std::vector<portus::RouteDef> routes;
    std::vector<WsCommand> commands;
    std::vector<Job> jobs;
    std::vector<Job> starts;
    std::vector<std::pair<int, portus::Middleware>> middlewares;
    std::vector<std::function<void(portus::HttpServerOptions&)>> changes;

private:
    std::shared_ptr<Services> services_;
};

struct AreaEntry {
    const char* name;
    void (*add)(Area&);
};
// Generated by CMake from cpp/areas/*/register.cpp.
const std::vector<AreaEntry>& areaEntries();

// JSON with the Cache-Control every private answer carries.
portus::Reply privateJson(const portus::Json& body, int status = 200);
}
