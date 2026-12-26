// Domain: planning-support
#include "client.hpp"
#include <algorithm>
#include <array>
#include "../input/js_text.hpp"
#include "../input/shape.hpp"
#include "portus/crypto.hpp"
#include "portus/util.hpp"
#include "implementation.hpp"
#include "revision_task.hpp"
#include "service_url.hpp"
#include "augur/contract_runtime.hpp" /* augur-inject:import:0423def6 */
#include "../contracts/praeforma_request_headers_contract.hpp" /* augur-inject:contract-predicate:345d5768 */

namespace actio::plansupport {
namespace {
using portus::Json;
constexpr int pageSize = 50;
constexpr int lastOffset = 9950;
constexpr std::size_t maxImageBytes = 1024 * 1024;

const shape::Type& specShape() {
    using namespace shape;
    static const auto type = object({
        {"id", text()}, {"projectId", text()}, {"code", text()}, {"title", text()},
        {"description", text().nullable()}, {"status", text()}, {"version", number()}, {"priority", text()},
        {"preconditions", array(text()).optional()}, {"postconditions", array(text()).optional()}});
    return type;
}

const shape::Type& detailShape() {
    using namespace shape;
    static const auto type = object({{"spec", specShape()}, {"targets", array(any())},
        {"acceptance", array(object({{"text", text()}, {"enabled", boolean()}, {"kind", text().optional()}}, Extra::Keep))}});
    return type;
}

// A dot segment is never an identifier.
std::string segment(const std::string& value) {
    if (value == "." || value == "..") throw PraeformaError("Pf の識別子が不正です");
    return portus::percent_encode_component(value);
}

std::string projectPath(const std::string& project) { return "/api/projects/" + segment(project); }

Json decode(const std::string& body) { return Json::parse(body, portus::JsonParseLimits{.max_depth = 512}); }

template<class Read>
Json everyPage(const shape::Type& page, Read read) {
    auto all = Json::array();
    for (int offset = 0;; offset += pageSize) {
        const auto parsed = shape::parse(page, read("?limit=50&offset=" + std::to_string(offset)));
        const auto& items = parsed.at("items").items();
        for (const auto& item : items) all.push_back(item);
        if (items.size() < pageSize) return all;
        if (offset >= lastOffset) throw PraeformaError("Pf の件数が取得上限を超えました");
    }
}
}

portus::HeaderList praeformaRequestHeaders(const std::string& baseUrl, const std::string& token, const std::string& method) { return ::augur::invoke_observed(::augur::ContractSpec{"C-210", "09cc997c", "areas/plansupport/praeforma/client.cpp:59"}, actio::contracts::praeforma_request_headers, [&]() -> portus::HeaderList { /* augur-inject:contract-wrap:09cc997c */
    portus::HeaderList headers{{"Accept", "*/*"}};
    if (!token.empty()) headers.emplace_back("Authorization", "Bearer " + token);
    if (method != "GET") {
        portus::Url url;
        portus::parse_url(baseUrl, url);
        headers.emplace_back("Origin", url.origin());
        headers.emplace_back("Content-Type", "application/json");
    }
    return headers;
}, baseUrl, token, method); /* augur-inject:contract-end:09cc997c */ }

PraeformaClient::PraeformaClient(Services& services, std::chrono::milliseconds limit)
    : services_(services), until_(std::chrono::steady_clock::now() + limit), base_(services.setting("PRAEFORMA_URL")), token_(services.setting("PRAEFORMA_TOKEN")) {
    if (base_.empty()) throw PraeformaError("PRAEFORMA_URL をサービス所有カタログから設定してください");
    portus::Url url;
    if (!validServiceUrl(base_, url)) throw PraeformaError("PRAEFORMA_URL が不正です");
}

portus::FetchResponse PraeformaClient::send(const std::string& method, const std::string& path, const Json* body) const {
    portus::FetchRequest request;
    request.method = method;
    request.headers = praeformaRequestHeaders(base_, token_, method);
    if (body) request.body = body->dump();
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(until_ - std::chrono::steady_clock::now()).count();
    if (left <= 0) throw PraeformaError("Pf の応答を待つ時間の上限に達しました");
    request.timeout_ms = static_cast<int>(std::min<std::int64_t>(left, 8'000));
    auto response = services_.fetch(withoutTrailingSlash(base_) + path, request);
    if (response.status == 404) throw PraeformaMissing(praeforma_missing);
    if (!response.ok()) throw PraeformaError("Pf との接続に失敗しました");
    return response;
}

Json PraeformaClient::get(const std::string& path) const { return decode(send("GET", path).body); }

Json PraeformaClient::implementationManifest(const std::string& project) const {
    auto manifest = shape::parse(manifestShape(), get(projectPath(project) + "/review-overlay/manifest"));
    if (manifest.at("projectId") != Json(project)) throw PraeformaError("Pf プロジェクトが一致しません");
    return manifest;
}

Json PraeformaClient::projects() const {
    using namespace shape;
    static const auto page = object({{"items", array(object({{"id", text()}, {"name", text()}}))}});
    return everyPage(page, [&](const std::string& query) { return get("/api/projects" + query); });
}

Json PraeformaClient::specs(const std::string& project) const {
    static const auto page = shape::object({{"items", shape::array(specShape())}});
    const auto path = projectPath(project) + "/specs";
    return everyPage(page, [&](const std::string& query) { return get(path + query); });
}

Json PraeformaClient::spec(const std::string& project, const std::string& spec) const {
    auto detail = shape::parse(detailShape(), get(projectPath(project) + "/specs/" + segment(spec)));
    if (detail.at("spec").at("projectId") != Json(project) || detail.at("spec").at("id") != Json(spec))
        throw PraeformaError("Pf 仕様の所属が一致しません");
    const auto fingerprint = portus::hex(portus::sha256(detail.dump()));
    detail.set("fingerprint", fingerprint);
    return detail;
}

Json PraeformaClient::revisionTasks(const std::string& project, const std::string& status, int offset) const {
    return parseRevisionTaskList(get(projectPath(project) + "/revision-tasks?limit=50&offset=" + std::to_string(offset)
        + "&status=" + status), project);
}

Json PraeformaClient::revisionTask(const std::string& project, const std::string& task) const {
    return parseRevisionTaskDetail(get(projectPath(project) + "/revision-tasks/" + segment(task)), project, task);
}

PraeformaClient::Image PraeformaClient::revisionTaskImage(const std::string& project, const std::string& task,
                                                          const std::string& shot) const {
    static constexpr std::array types{"image/jpeg", "image/png", "image/webp"};
    auto response = send("GET", projectPath(project) + "/revision-tasks/" + segment(task) + "/images/" + segment(shot));
    const auto header = response.headers.combined("content-type").value_or("");
    auto type = portus::to_lower(jsTrim(header.substr(0, header.find(';'))));
    if (!std::ranges::contains(types, type)) throw PraeformaError("Pf の画像の種類が不正です");
    if (response.body.size() > maxImageBytes) throw PraeformaError("Pf の画像が大きすぎます");
    return {std::move(type), std::move(response.body)};
}

void PraeformaClient::updateRevisionTask(const std::string& project, const std::string& task, const Json& patch) const {
    checkRevisionTaskUpdate(decode(send("PATCH", projectPath(project) + "/revision-tasks/" + segment(task), &patch).body),
        project, task);
}
}
