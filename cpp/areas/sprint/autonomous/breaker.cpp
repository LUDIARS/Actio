// Domain: autonomous-sprint
#include "breaker.hpp"
#include "portus/url.hpp"
#include "portus/util.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:e752653c */
#include "../contracts/breaker_status_contract.hpp" /* augur-inject:contract-predicate:f5c25f18 */

namespace actio::sprint {
Breaker interpretBreakerStatus(std::optional<int> status) { return ::augur::invoke_observed(::augur::ContractSpec{"C-231", "469f7dac", "areas/sprint/autonomous/breaker.cpp:7"}, actio::contracts::breaker_status, [&]() -> Breaker { /* augur-inject:contract-wrap:469f7dac */
    if (status == 200) return Breaker::Allowed;
    return status == 409 ? Breaker::Open : Breaker::Unavailable;
}, status); /* augur-inject:contract-end:469f7dac */ }

std::string_view breakerName(Breaker verdict) {
    switch (verdict) {
    case Breaker::Allowed: return "allowed";
    case Breaker::Open: return "open";
    case Breaker::Unavailable: break;
    }
    return "unavailable";
}

Breaker checkSprintBreaker(Call& call, portus::FetchCancelFlag cancel) {
    call.releaseDb();
    const auto endpoint = call.services.setting("CONCORDIA_URL");
    portus::Url url;
    if (!portus::parse_url(std::string(portus::trim(endpoint)), url) || (url.scheme != "http" && url.scheme != "https")
        || !url.userinfo.empty())
        return interpretBreakerStatus(std::nullopt);
    portus::FetchRequest request;
    request.method = "POST";
    request.headers = {{"Content-Type", "application/json"}, {"Accept", "*/*"}};
    request.body = R"({"source":"actio_sprint"})";
    request.timeout_ms = 5000;
    request.ignore_body = true;  // The status is the whole answer.
    request.cancel = std::move(cancel);
    try {
        // The path is absolute, so a path inside CONCORDIA_URL is dropped, as `new URL(path, base)` does.
        return interpretBreakerStatus(
            call.services.fetch(url.origin() + "/v1/autonomous-loop/circuit-breaker/check", request).status);
    } catch (const portus::FetchCancelled&) {
        throw;  // The caller or the process stopped, which says nothing about the breaker.
    } catch (const portus::FetchError&) {
        // The caller records that the check was unavailable.
        return interpretBreakerStatus(std::nullopt);
    }
}
}
