#include "protocol.hpp"
#include "portus/util.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:a1fb325f */
#include "../../contracts/ws_connected_contract.hpp" /* augur-inject:contract-predicate:8e815b9b */

namespace actio {
using portus::Json;

Json connectedMessage(std::string_view session, const Json& user) { return ::augur::invoke_observed(::augur::ContractSpec{"C-66", "13075c2a", "src/ws/protocol.cpp:7"}, actio::contracts::ws_connected_contract, [&]() -> Json { /* augur-inject:contract-wrap:13075c2a */
    return Json::object({
        {"type", "connected"}, {"session_id", session},
        {"user", Json::object({{"id", user.at("id")}, {"name", user.at("name")}, {"role", user.at("role")}})}
    });
}, session, user); /* augur-inject:contract-end:13075c2a */ }

Json wsError(std::string_view code, std::string_view message) {
    return Json::object({{"type", "error"}, {"code", code}, {"message", message}});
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
