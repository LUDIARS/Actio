#pragma once
// Synchronizing and deleting a project, shared by REST, WebSocket and the periodic job.
#include <memory>
#include "database.hpp"
#include "project.hpp"
#include "sync_lock.hpp"

namespace actio::pm {
// While ACTIO_PM_NODE_PORT is set, Node owns the synchronization: its lock lives in its own process.
bool delegatedToNode(const Services& services);

class Operations {
public:
    // Run the sync in this process. Throws WriteError 409 while the project is being synchronized or deleted, and
    // 404 when it is gone.
    portus::Json synchronize(Services& services, const std::string& id);
    // Delete the project and everything below it. Throws like synchronize.
    void remove(Services& services, const std::string& id);
    bool running(std::string_view project) const { return lock_.running(project); }

private:
    SyncLock lock_;
};

// POST /projects/:id/sync, for the REST route and pm.sync. `user` is recorded in the activity log.
portus::Json syncAnswer(Operations& operations, Services& services, const Project& project, std::string_view user);
portus::Json deleteAnswer(Operations& operations, Services& services, const Project& project, std::string_view user);
portus::Json statusAnswer(const Operations& operations, const Project& project);
// The same two operations on Node, for WebSocket commands while Node owns them. Node writes its own activity log.
portus::Json askNode(const Services& services, const char* method, std::string_view project, std::string_view suffix);

// One tick: due syncs, reminders, then one conflict for the model. One project's failure never stops the others.
void runCycle(Operations& operations, Services& services, std::int64_t now);
}
