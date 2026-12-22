#include <atomic>
#include "actio/app.hpp"

namespace actio {
namespace {
// Set while a thread answers an HTTP request. Jobs, WebSocket commands and deferred work have threads of their own.
thread_local bool answering = false;

struct Answering {
    Answering() { answering = true; }
    ~Answering() { answering = false; }
};
}

void limitOutbound(App& app, std::size_t atOnce) {
    app.options.middlewares.insert(app.options.middlewares.begin(), [](portus::RequestContext&, const portus::Next& next) {
        const Answering scope;
        return next();
    });
    app.services->fetch = [fetch = app.services->fetch, waiting = std::make_shared<std::atomic<std::size_t>>(0), atOnce](
                              const std::string& url, const portus::FetchRequest& request) {
        if (!answering) return fetch(url, request);
        struct Slot {
            std::atomic<std::size_t>& taken;
            const std::size_t before = taken.fetch_add(1);
            ~Slot() { --taken; }
        } const slot{*waiting};
        if (slot.before >= atOnce) throw portus::FetchError("too many requests are waiting for other services");
        return fetch(url, request);
    };
}
}
