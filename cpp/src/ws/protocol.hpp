// Domain: realtime-channel
#pragma once
#include <cstdint>
#include "portus/json.hpp"

namespace actio {
portus::Json connectedMessage(std::string_view session, const portus::Json& user);
portus::Json wsError(std::string_view code, std::string_view message);
// The failure of one command, named so the caller can tell which of its requests it answers.
portus::Json wsError(std::string_view code, std::string_view message, std::string_view module, std::string_view action);
portus::Json wsResponse(std::string_view module, std::string_view action, portus::Json payload);
portus::Json wsNotification(std::string_view event, portus::Json payload, std::int64_t now);
}
