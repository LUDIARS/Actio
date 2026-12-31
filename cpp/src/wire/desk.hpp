// Domain: service-link
#pragma once
// Turns the params of one operation into the request its HTTP route serves, runs it, and turns the reply back. The link
// has checked the caller and the scope before; what the caller may see is decided by the route, as for anyone else.
#include <functional>
#include <map>
#include <optional>
#include <string>
#include "operations.hpp"
#include "portus/http.hpp"

namespace actio::wire {
struct Refused {
    Failure code;
    bool retryable = false;
    std::string message;
};
struct Answer {
    std::string body;  // CBOR
    std::optional<Refused> refused;
};

using Setting = std::function<std::string(const std::string&)>;

// Thread-safety: thread-safe
class Desk {
public:
    // Throws std::logic_error when an operation has no route.
    Desk(const portus::HttpServerOptions& options, Setting setting);
    // `caller` is the service the link has proved.
    Answer answer(const Operation& operation, const portus::Json& params, const std::string& caller) const;

private:
    portus::Reply run(portus::RequestContext& request, std::size_t index) const;

    const Setting setting_;
    std::vector<portus::Middleware> middlewares_;
    std::map<std::uint16_t, std::shared_ptr<const portus::RouteDef>> routes_;
};
}
