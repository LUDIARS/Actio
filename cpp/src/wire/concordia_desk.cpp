// Domain: service-link
#include "concordia_desk.hpp"
#include <algorithm>
#include <chrono>
#include <mutex>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include "portus/cbor.hpp"
#include "portus/id.hpp"
#include "portus/service_session.hpp"

namespace actio::wire {
namespace {
using portus::Json;
using Kind = DelegationError::Kind;
constexpr std::string_view concordia = "concordia";
constexpr std::chrono::seconds answerWithin{5};
constexpr std::int64_t dayMs = 86'400'000;

// The refusals of Concordia's contract that Actio tells apart.
enum class Refusal : std::uint16_t {
    VersionUnsupported = 0x0c01, Unauthenticated = 0x0c02, Forbidden = 0x0c03, InvalidArgument = 0x0c04, ProjectUnregistered = 0x0c07,
};
bool means(const celeritas::Refused& refused, Refusal refusal) { return refused.code == std::to_underlying(refusal); }

// Concordia's own text may name what it holds, so people read ours.
DelegationError errorFor(const celeritas::Refused& refused) {
    if (means(refused, Refusal::ProjectUnregistered)) return {Kind::Refused, "このプロジェクトは Concordia に登録されていません"};
    if (means(refused, Refusal::Unauthenticated) || means(refused, Refusal::Forbidden))
        return {Kind::Refused, "Concordia が Actio からの委託を認めていません。サービスの登録を確かめてください"};
    if (means(refused, Refusal::VersionUnsupported) || means(refused, Refusal::InvalidArgument))
        return {Kind::Refused, "Concordia が委託の形を受け付けませんでした"};
    return {Kind::Unsettled, "Concordia が今は答えられません"};
}

Json checked(const Json& delegation) {
    const auto& id = delegation.at("id");
    if (!id.is_string() || id.as_string().empty() || !delegation.at("state").is_string() || !delegation.at("final").is_bool())
        throw DelegationError(Kind::Unsettled, "Concordia の答えの形が違います");
    return delegation;
}
}

ConcordiaDesk::ConcordiaDesk(const celeritas::Peer& peer, portus::ServiceSession& session)
    : peer_(peer), session_(&session), chains_(peer) {}

void ConcordiaDesk::stop() {
    // First, because a chain that asks for a credential would wait for the lock below.
    chains_.stop();
    const std::lock_guard lock(use_);
    session_ = nullptr;
}

std::string ConcordiaDesk::credential() {
    const std::shared_lock lock(use_);
    return session_ ? session_->token_for(concordia).value_or("") : std::string();
}

Json ConcordiaDesk::ask(DelegationOperation operation, const Json& params) {
    const auto encoded = portus::cbor_encode(params).bytes;
    if (!encoded) throw DelegationError(Kind::Refused, "委託の中身を送れる形にできません");
    // A credential may have been withdrawn since it was issued, so a rejected one is replaced once.
    for (const bool last : {false, true}) {
        const auto token = credential();
        if (token.empty()) throw DelegationError(Kind::Unsettled, "Concordia を呼ぶ資格を Cernere から受け取れません");
        auto answer = peer_.call({.operation = std::to_underlying(operation), .contract_version = delegationVersion,
                                  .service_auth = token, .params = *encoded}, answerWithin);
        if (answer.body) return std::move(*answer.body);
        if (!answer.refused) throw DelegationError(Kind::Unsettled, "Concordia から答えがありません");
        if (last || !means(*answer.refused, Refusal::Unauthenticated)) throw errorFor(*answer.refused);
        const std::shared_lock lock(use_);
        if (session_) session_->forget_token(concordia);
    }
    std::unreachable();
}

Json ConcordiaDesk::submit(const Json& request) {
    const auto answer = ask(DelegationOperation::Submit, request);
    auto delegation = checked(answer.at("delegation"));
    if (!answer.at("created").is_bool() || request.at("requestKey").as_string().empty()
        || delegation.at("requestKey") != request.at("requestKey"))
        throw DelegationError(Kind::Unsettled, "Concordia の受付と委託が一致しません");
    return delegation;
}

std::vector<Json> ConcordiaDesk::read(const std::vector<std::string>& ids) {
    std::set<std::string> pending(ids.begin(), ids.end());
    if (ids.empty() || ids.size() > 50 || pending.size() != ids.size())
        throw DelegationError(Kind::Refused, "委託の番号は重なりのない 1〜50 件で指定してください");
    auto wanted = Json::array();
    for (const auto& id : ids) wanted.push_back(id);
    const auto answer = ask(DelegationOperation::Read, Json::object({{"ids", std::move(wanted)}}));
    std::vector<Json> found;
    // The two lists must account for each requested id exactly once, before any row is settled.
    const DelegationError mismatch(Kind::Unsettled, "Concordia の答えと委託の番号が一致しません");
    if (!answer.at("delegations").is_array() || !answer.at("missing").is_array()) throw mismatch;
    auto next = ids.begin();
    for (const auto& delegation : answer.at("delegations").items()) {
        found.push_back(checked(delegation));
        const auto& id = delegation.at("id").as_string();
        next = std::find(next, ids.end(), id);
        if (next == ids.end() || !pending.erase(id)) throw mismatch;
        ++next;
    }
    for (const auto& id : answer.at("missing").items())
        if (!id.is_string() || !pending.erase(id.as_string())) throw mismatch;
    if (!pending.empty()) throw mismatch;
    return found;
}

void ConcordiaDesk::watch(const std::string& id, std::function<void()> moved, std::function<void()> ended) {
    celeritas::ChainRequest request;
    request.operation = std::to_underlying(DelegationOperation::Watch);
    request.contract_version = delegationVersion;
    request.params = Json::object({{"id", id}});
    // The root and one unit for each of up to 30 changes. With fewer, a change would arrive only at the end.
    request.context = {.chain = portus::uuidv4(), .unit_limit = 31};
    // The longest a chain may take. A delegation can take longer; whoever still cares watches again.
    request.timing.timeout_ms = dayMs;
    request.credentials = [this](std::uint16_t) { return celeritas::ChainCredentials{.service_auth = credential()}; };
    celeritas::ChainEvents events;
    events.advanced = [moved = std::move(moved)](const portus::ChainCall&, const portus::ChainEnvelope&) { moved(); };
    events.ended = [this, ended = std::move(ended)](const portus::ChainCall&, celeritas::ChainEnd, const std::optional<celeritas::Refused>& refused) {
        if (refused && means(*refused, Refusal::Unauthenticated)) {
            const std::shared_lock lock(use_);
            if (session_) session_->forget_token(concordia);
        }
        ended();
    };
    const std::shared_lock lock(use_);
    if (!session_) return;
    chains_.start(std::move(request), std::move(events));
}
}
