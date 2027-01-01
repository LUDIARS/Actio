#include "task_pull_requests.hpp"
#include <array>
#include <cmath>
#include "portus/text.hpp"
#include "portus/url.hpp"

namespace actio::screens {
namespace {
using portus::Json;
using Word = std::pair<std::string_view, std::string_view>;

template<std::size_t Size>
std::string word(const std::array<Word, Size>& words, const std::string& value, const std::string& otherwise) {
    for (const auto& [key, label] : words) if (key == value) return std::string(label);
    return otherwise;
}

// One entry with the review judged against the newest commit, or null for an entry of another shape.
Json factsOf(const Json& request) {
    const auto& provider = request.at("provider").as_string();
    const auto& repository = request.at("repository").as_string();
    const double number = request.at("number").as_number();
    if ((provider != "revisor" && provider != "github") || repository.empty() || !request.at("id").is_string()
        || !(number >= 1 && number <= 9007199254740991.0) || std::trunc(number) != number) return {};
    const auto& head = request.at("head_sha");
    const bool stale = head.as_string().empty() || head != request.at("reviewed_head_sha");
    auto review = request.at("review").is_string() ? request.at("review").as_string() : std::string("unknown");
    if (stale && (review == "test_ok" || review == "approved" || review == "success")) review = "stale";
    const auto& seen = request.at("observed_at").as_string();
    const auto& address = request.at("url").as_string();
    portus::Url url;
    const bool linked = portus::parse_url(address, url) && (url.scheme == "https" || url.scheme == "http");
    return Json::object({{"id", request.at("id")}, {"label", (provider == "revisor" ? "Rv " : "GitHub ") + repository + " #" + Json(number).dump()},
        {"url", linked ? Json(address) : Json()}, {"state", request.at("state").as_string()}, {"review", review},
        {"reflection", request.at("reflection").as_string()}, {"seenAt", portus::parse_iso8601_ms(seen) ? Json(seen) : Json()}});
}

Html entry(const Json& facts) {
    static constexpr std::array<Word, 7> reviews{{{"test_ok", "テスト成功"}, {"approved", "承認済み"}, {"queued", "審査待ち"},
        {"running", "審査中"}, {"failed", "テスト失敗"}, {"action_required", "修正待ち"}, {"stale", "再レビューが必要"}}};
    static constexpr std::array<Word, 4> states{{{"open", "オープン"}, {"draft", "下書き"}, {"merged", "マージ済み"}, {"closed", "クローズ"}}};
    static constexpr std::array<Word, 3> reflections{{{"unknown", "反映未確認"}, {"pending", "反映待ち"}, {"verified", "反映確認済み"}}};
    const auto& label = facts.at("label").as_string();
    const auto& review = facts.at("review").as_string();
    return html(R"(<div>{} — {} · {} · {}<small>（取得: {}）</small></div>)",
        facts.at("url").is_string() ? html(R"(<a href="{}" target="_blank" rel="noopener noreferrer">{}</a>)", Link(facts.at("url").as_string()), label) : html("{}", label),
        word(states, facts.at("state").as_string(), "状態不明"), word(reviews, review, review),
        word(reflections, facts.at("reflection").as_string(), "反映未確認"),
        facts.at("seenAt").is_string() ? facts.at("seenAt").as_string() : std::string("取得日時不明"));
}
}

Json pullRequestFacts(const Json& payload) {
    auto all = Json::array();
    for (const auto& request : payload.at("pull_requests").items())
        if (auto facts = factsOf(request); !facts.is_null()) all.push_back(std::move(facts));
    return all;
}

Html pullRequests(const Json& payload) {
    Html entries;
    for (const auto& facts : pullRequestFacts(payload).items()) entries += entry(facts);
    return entries.empty() ? entries : html(R"(<div class="task-prs" aria-label="関連PR">{}</div>)", entries);
}
}
