#pragma once
#include "actio/area.hpp"
#include "actio/pm_operations.hpp"
#include "portus/event_loop.hpp"
#include "portus/thread_pool.hpp"

namespace actio {
// Everything one process serves, before a socket is opened.
struct App {
    portus::HttpServerOptions options;
    std::shared_ptr<Services> services;
    std::vector<WsCommand> commands;
    std::vector<Job> jobs;
};

// Register the routes migrated before the areas existed, then every area, and order the table so that a
// literal segment wins over a parameter. Throws std::invalid_argument when two rows claim one method and path.
App assembleApp(std::string version, std::shared_ptr<Services> services, PmFetch pm = {},
                const std::vector<AreaEntry>& areas = areaEntries());

// Exposed for tests.
void orderRoutes(std::vector<portus::RouteDef>& routes);

// Runs jobs on one worker thread. Construct it only when this process owns the periodic work: Node and the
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
    std::unique_ptr<portus::ThreadPool> worker_;
};
// ACTIO_BACKGROUND_JOBS: unset or 0 is off, 1 is on, anything else is a startup error.
bool backgroundJobsEnabled(const Setting& setting);
}
