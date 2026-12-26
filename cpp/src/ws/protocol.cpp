// Domain: realtime-channel
#include "protocol.hpp"
#include "portus/util.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:a1fb325f */
#include "../../contracts/ws_connected_contract.hpp" /* augur-inject:contract-predicate:dcf2d442 */

namespace actio {
using portus::Json;

Json connectedMessage(std::string_view session, const Json& user) { return ::augur::invoke_observed(::augur::ContractSpec{"C-66", "da0a6663", "src/ws/protocol.cpp:8"}, actio::contracts::ws_connected_contract, [&]() -> Json { /* augur-inject:contract-wrap:da0a6663 */
    return Json::object({
        {"type", "connected"}, {"session_id", session},
        {"user", Json::object({{"id", user.at("id")}, {"name", user.at("name")}, {"role", user.at("role")}})}
    });
}, session, user); /* augur-inject:contract-end:da0a6663 */ }

Json wsError(std::string_view code, std::string_view message) {
    return Json::object({{"type", "error"}, {"code", code}, {"message", message}});
}

Json wsError(std::string_view code, std::string_view message, std::string_view module, std::string_view action) {
    return Json::object({{"type", "error"}, {"code", code}, {"message", message}, {"module", module}, {"action", action}});
}

Json wsResponse(std::string_view module, std::string_view action, Json payload) {
    return Json::object({{"type", "module_response"}, {"module", module}, {"action", action},
                         {"payload", std::move(payload)}});
}

Json wsNotification(std::string_view event, Json payload, std::int64_t now) {
    return Json::object({{"type", "notification"}, {"event", event}, {"payload", std::move(payload)},
                         {"timestamp", portus::iso_time(now)}});
}
}
