// Domain: service-runtime
#include <algorithm>
#include <list>
#include <map>
#include <mutex>
#include "actio/app.hpp"
#include "portus/url.hpp"

namespace actio {
namespace {
using Flag = std::shared_ptr<const std::atomic<bool>>;

// The HTTP request this thread answers. Jobs, WebSocket commands and deferred work have threads of their own.
struct Answer {
    // Set for a GET, whose waits nobody needs once the caller has hung up.
    Flag hungUp;
    bool refused = false;
};
thread_local Answer* answering = nullptr;

struct Answering {
    explicit Answering(Answer& answer) { answering = &answer; }
    ~Answering() { answering = nullptr; }
};

portus::Reply busy() {
    return portus::json(portus::Json::object({{"error",
        "ほかのサービスの応答を待つ要求が多いため、いまは受け付けられません。少し待ってから、もう一度試してください"}}), 503);
}

std::string originOf(const std::string& address) {
    portus::Url url;
    return portus::parse_url(address, url) ? url.origin() : address;
}

class Waits {
public:
    Waits(std::weak_ptr<Services> services, std::size_t atOnce, std::size_t perPeer)
        : services_(std::move(services)), atOnce_(atOnce), perPeer_(perPeer) {}

    // One place among the waits, given back when it ends.
    class Place {
    public:
        Place(Waits& waits, const std::string& url) : waits_(waits), peer_(originOf(url)) {
            const std::lock_guard lock(waits_.mutex_);
            auto& here = waits_.peers_[peer_];
            if (waits_.total_ >= waits_.atOnce_ || here >= waits_.perPeer_) {
                if (here == 0) waits_.peers_.erase(peer_);
                throw OutboundBusy();
            }
            ++here;
            ++waits_.total_;
        }
        ~Place() {
            const std::lock_guard lock(waits_.mutex_);
            if (entry_) waits_.cancellable_.erase(*entry_);
            if (--waits_.peers_[peer_] == 0) waits_.peers_.erase(peer_);
            --waits_.total_;
        }
        Place(const Place&) = delete;
        Place& operator=(const Place&) = delete;

        // A flag that is raised when the caller hangs up or the process ends.
        portus::FetchCancelFlag endWith(Flag hungUp) {
            const std::lock_guard lock(waits_.mutex_);
            auto cancel = std::make_shared<std::atomic<bool>>(false);
            entry_ = waits_.cancellable_.insert(waits_.cancellable_.end(), {std::move(hungUp), cancel});
            waits_.raise();
            return cancel;
        }

    private:
        Waits& waits_;
        const std::string peer_;
        std::optional<std::list<std::pair<Flag, std::shared_ptr<std::atomic<bool>>>>::iterator> entry_;
    };

    void sweep() {
        const std::lock_guard lock(mutex_);
        raise();
    }

private:
    void raise() {
        const auto services = services_.lock();
        const bool stopping = !services || services->stopping();
        for (const auto& [hungUp, cancel] : cancellable_)
            if (stopping || hungUp->load()) *cancel = true;
    }

    const std::weak_ptr<Services> services_;
    const std::size_t atOnce_, perPeer_;
    std::mutex mutex_;
    std::map<std::string, std::size_t> peers_;
    std::size_t total_ = 0;
    std::list<std::pair<Flag, std::shared_ptr<std::atomic<bool>>>> cancellable_;
};
}

std::function<void()> limitOutbound(App& app, std::size_t atOnce, std::size_t perPeer) {
    app.options.middlewares.insert(app.options.middlewares.begin(), [](portus::RequestContext& request, const portus::Next& next) {
        Answer answer{request.method == "GET" ? Flag(request.disconnected) : Flag(), false};
        const Answering scope(answer);
        // Each route has its own words for a service it cannot reach, and they send people to check its settings.
        try {
            auto reply = next();
            return answer.refused && reply.status >= 500 ? busy() : reply;
        } catch (...) {
            if (answer.refused) return busy();
            throw;
        }
    });
    const auto waits = std::make_shared<Waits>(app.services, atOnce, perPeer);
    app.services->fetch = [fetch = app.services->fetch, waits](const std::string& url, const portus::FetchRequest& request) {
        if (!answering) return fetch(url, request);
        try {
            Waits::Place place(*waits, url);
            // A write may reach the service although nobody hears the answer, so only reads end early.
            if (request.cancel || !answering->hungUp || request.method != "GET") return fetch(url, request);
            auto ending = request;
            ending.cancel = place.endWith(answering->hungUp);
            return fetch(url, ending);
        } catch (const OutboundBusy&) {
            answering->refused = true;
            throw;
        }
    };
    return [waits] { waits->sweep(); };
}
}
