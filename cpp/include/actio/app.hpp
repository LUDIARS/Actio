#pragma once
#include "actio/area.hpp"
#include "actio/pm_operations.hpp"
#include "portus/event_loop.hpp"

namespace actio {
// Everything one process serves, before a socket is opened.
struct App {
    portus::HttpServerOptions options;
    std::shared_ptr<Services> services;
    std::vector<WsCommand> commands;
    std::vector<Job> jobs;
    // Hand these to Services::defer once.
    std::vector<Job> starts;
};

// Register the routes migrated before the areas existed, then every area, and order the table so that a
// literal segment wins over a parameter. Throws std::invalid_argument when two rows claim one method and path.
App assembleApp(std::string version, std::shared_ptr<Services> services, PmFetch pm = {},
                const std::vector<AreaEntry>& areas = areaEntries());

// Lets at most `atOnce` HTTP handlers wait for other services, and `perPeer` of them for one service. One more gets
// OutboundBusy, so a slow service never takes every worker and the rest of the API stays quick. Call it before the server
// starts. The returned function ends the reads whose caller has hung up, and all reads once the process ends: call it
// regularly and after Services::stop.
std::function<void()> limitOutbound(App& app, std::size_t atOnce, std::size_t perPeer);

// Exposed for tests.
void orderRoutes(std::vector<portus::RouteDef>& routes);

// Runs each job on its own thread, so a slow sync never delays the others. Construct it only when this process owns the periodic work: Node and the
// candidate must never both deliver notifications or advance sprints against one database.
class JobRunner {
public:
    JobRunner(portus::EventLoop& loop, std::shared_ptr<Services> services, std::vector<Job> jobs);
    ~JobRunner();
    JobRunner(const JobRunner&) = delete;
    JobRunner& operator=(const JobRunner&) = delete;

private:
    struct Entry;
    void submit(const std::shared_ptr<Entry>& entry);
    portus::EventLoop& loop_;
    std::shared_ptr<Services> services_;
    std::vector<std::shared_ptr<Entry>> entries_;
};
// ACTIO_BACKGROUND_JOBS: unset or 0 is off, 1 is on, anything else is a startup error.
bool backgroundJobsEnabled(const Setting& setting);
}
