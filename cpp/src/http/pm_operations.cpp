#include "actio/pm_operations.hpp"
#include "actio/local_access.hpp"
#include "portus/util.hpp"
#include <charconv>
#include <stdexcept>
#include "augur/contract_runtime.hpp" /* augur-inject:import:f1be8300 */
#include "../../contracts/pm_operations_contract.hpp" /* augur-inject:contract-predicate:135123a4 */

namespace actio {
namespace {
constexpr auto projectPath = "/api/pm/projects/";

portus::Reply pmError(std::string_view message, int status) {
    return portus::json(portus::Json::object({{"error", message}}), status, {{"Cache-Control", "no-store"}});
}

portus::Reply relayPmProject(const portus::RequestContext& request, bool localMode,
                            const PmFetch& fetch, std::string_view method, std::string_view suffix) { return ::augur::invoke_observed(::augur::ContractSpec{"C-77", "a4d14ff2", "src/http/pm_operations.cpp:15"}, actio::contracts::pm_operations_contract, [&]() -> portus::Reply { /* augur-inject:contract-wrap:a4d14ff2 */
    if (!localMode) return pmError("Authentication required", 401);
    if (!allowsLocalOwner(request)) return pmError("local_access_required", 403);
    const auto& id = request.params.at("id").as_string();
    // Dot segments can be normalized as path traversal by the upstream URL parser.
    if (id.empty() || id.contains('\0') || id == "." || id == "..")
        return pmError("Project not found", 404);
    if (!fetch) return pmError("PM operation service unavailable", 503);

    auto path = projectPath + portus::percent_encode_component(id);
    path.append(suffix);
    portus::FetchRequest upstream;
    upstream.method = method;
    upstream.timeout_ms = method == "POST" ? 120000 : 8000;
    upstream.max_response_bytes = 1024 * 1024;
    upstream.headers.emplace_back("Accept", "application/json");
    try {
        // Forward only the selected method and encoded project ID. The Node service authenticates its loopback peer.
        auto response = fetch(path, upstream);
        if (response.status != 200 && (response.status < 400 || response.status > 599))
            return pmError("Invalid PM operation response", 502);
        const auto body = portus::Json::parse(response.body);
        if (!body.is_object() || (response.status != 200 && (!body.find("error") || !body.at("error").is_string())))
            return pmError("Invalid PM operation response", 502);
        return portus::Reply(response.status, std::move(response.body), {
            {"Content-Type", "application/json; charset=utf-8"}, {"Cache-Control", "no-store"},
        });
    } catch (const portus::FetchError&) {
        // A timed-out mutation may still be running on Node. Never replay it here.
        return pmError("PM operation service unavailable", 503);
    } catch (const portus::JsonError&) {
        return pmError("Invalid PM operation response", 502);
    }
}, request, localMode, fetch, method, suffix); /* augur-inject:contract-end:a4d14ff2 */ }
}

void addPmOperationRoutes(portus::HttpServerOptions& options, bool localMode, PmFetch fetch) {
    const auto add = [&](std::string_view method, std::string_view suffix) {
        auto route = std::string(projectPath) + "{id}";
        route.append(suffix);
        options.routes.emplace_back(std::string(method), std::move(route),
            [localMode, fetch, method, suffix](portus::RequestContext& request) {
                return relayPmProject(request, localMode, fetch, method, suffix);
            });
    };
    add("POST", "/sync");
    add("GET", "/sync/status");
    add("DELETE", "");
}

PmFetch makePmNodeTransport(std::string_view nodePort, int listenPort) {
    if (nodePort.empty()) return {};
    int port = 0;
    const auto end = nodePort.data() + nodePort.size();
    const auto parsed = std::from_chars(nodePort.data(), end, port);
    if (parsed.ec != std::errc{} || parsed.ptr != end || port < 1 || port > 65535 || port == listenPort)
        throw std::invalid_argument("ACTIO_PM_NODE_PORT must identify a distinct loopback port");
    return [origin = "http://127.0.0.1:" + std::to_string(port)](
                const std::string& path, const portus::FetchRequest& request) {
        return portus::fetch(origin + path, request);
    };
}
}
