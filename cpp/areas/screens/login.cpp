// Domain: web-frontend
// /login and /logout. The button leads to /login/start (access), which sends this window to Cernere and back.
#include <algorithm>
#include <array>
#include "menu.hpp"
#include "plain.hpp"
#include "screen.hpp"

namespace actio::screens {
namespace {
// The reasons /login/callback gives. Any other word in the address shows nothing.
std::string_view explain(std::string_view reason) {
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 5> sentences{{
        {"expired", "ログインの受け付けが切れました。もう一度「パスキーで続ける」を押してください。"},
        {"refused", "Cernere でログインを確認できませんでした。もう一度お試しください。"},
        {"unavailable", "Cernere につながりませんでした。少し待ってから、もう一度お試しください。"},
        {"settings", "この Actio には、Cernere のログインが設定されていません。"},
        {"error", "ログインを完了できませんでした。もう一度お試しください。"}}};
    const auto found = std::ranges::find(sentences, reason, &std::pair<std::string_view, std::string_view>::first);
    return found == sentences.end() ? std::string_view() : found->second;
}
}

void addLoginScreens(Area& area, Screens& screens) {
    area.route("GET", "/login", Guard::open(), [](HttpCall& call) {
        if (!call.principal.anonymous()) return Screen::go("/");
        const auto reason = explain(call.request.query_first("failed").value_or(""));
        const auto message = reason.empty() ? Html() : html(R"(<p class="login-error" role="alert">{}</p>)", reason);
        return showPlain(call, {.title = "ログイン", .stylesheet = "login.css", .body = html(R"(<main class="login-page"><div class="login-card">
<div class="login-head"><h1>Actio</h1>{}</div>
{}
<a class="button primary" href="/login/start">パスキーで続ける</a>
<p class="login-note">はじめての方も、このボタンから Cernere のアカウントを作れます</p>
</div></main>)", themeSwitch(call), message), .script = true});
    });
    screens.post("/logout", [dispatch = Dispatch::attach(area)](Screen& screen) {
        const auto body = portus::Json::object();
        const auto answer = dispatch->call(screen.call.request, "POST", "/api/auth/logout", &body);
        auto reply = Screen::go("/login");
        for (const auto& [name, value] : answer.headers) if (name == "Set-Cookie") reply.headers.emplace_back(name, value);
        return reply;
    });
}
}
