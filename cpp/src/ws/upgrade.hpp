#pragma once
#include "portus/http_websocket.hpp"

namespace actio {
std::optional<portus::Json> authorizeWebSocket(bool localMode, const portus::RequestHead& request,
                                               std::string_view peer);
}
