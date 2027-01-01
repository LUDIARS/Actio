#include "screen.hpp"
#include <algorithm>
#include <array>
#include <format>
#include "menu.hpp"
#include "portus/text.hpp"
#include "portus/url.hpp"

namespace actio::screens {
namespace {
constexpr std::int64_t japan_offset_ms = 9 * 60 * 60 * 1000;

// A form of another site must not act as the reader. Browsers name the sender in one of these headers.
bool sentFromHere(const portus::Headers& headers) {
    if (const auto* site = headers.find("sec-fetch-site")) return *site == "same-origin";
    portus::Url origin;
    return portus::parse_url(headers.get("origin"), origin) && origin.host_header() == portus::to_lower(headers.get("host"));
}
}

std::string withQuery(std::string address, std::string_view name, std::string_view value) {
    std::string kept;
    const auto start = address.find('?');
    if (start != std::string::npos) {
        for (const auto& pair : portus::split(std::string_view(address).substr(start + 1), '&')) {
            if (!pair.empty() && std::string_view(pair).substr(0, pair.find('=')) != name) kept += '&' + pair;
        }
        address.resize(start);
    }
    if (!value.empty()) kept += '&' + std::string(name) + '=' + portus::percent_encode_component(value);
    if (!kept.empty()) kept.front() = '?';
    return address + kept;
}

std::string japanInput(std::int64_t milliseconds) { return portus::iso_time(milliseconds + japan_offset_ms).substr(0, 16); }

std::string japanInput(std::string_view iso) {
    const auto at = portus::parse_iso8601_ms(iso);
    return at ? japanInput(*at) : std::string();
}

std::string japanTime(std::string_view iso) {
    const auto at = portus::parse_iso8601_ms(iso);
    if (!at) return "—";
    static constexpr std::array days{"日", "月", "火", "水", "木", "金", "土"};
    const std::chrono::sys_time<std::chrono::milliseconds> local{std::chrono::milliseconds(*at + japan_offset_ms)};
    const auto day = std::chrono::floor<std::chrono::days>(local);
    const std::chrono::year_month_day date{day};
    const std::chrono::hh_mm_ss time{local - day};
    return std::format("{}/{}({}) {:02}:{:02}", unsigned(date.month()), unsigned(date.day()),
                       days[std::chrono::weekday(day).c_encoding()], time.hours().count(), time.minutes().count());
}

Screen::Screen(HttpCall& call, const Dispatch& dispatch)
    : call(call), dispatch_(dispatch),
      fields_(portus::parse_query_string(call.request.method == "POST" ? call.request.body : call.request.raw_query)) {}

Answer Screen::ask(const std::string& method, const std::string& target, const portus::Json* body) const {
    call.releaseDb();
    const auto reply = dispatch_.call(call.request, method, target, body);
    Answer answer;
    answer.status = reply.status;
    try {
        answer.body = portus::Json::parse(reply.body);
    } catch (const portus::JsonError&) {
        // Only an answer without a body, or a broken one, which the status describes.
    }
    if (reply.status >= 400) {
        const auto& said = answer.body.at("error").as_string();
        answer.error = said.empty() ? "HTTP " + std::to_string(reply.status) : said;
    }
    return answer;
}

std::string Screen::field(std::string_view name) const {
    const auto& value = fields_.at(name);
    return portus::utf8_valid(value.as_string()) ? value.as_string() : std::string();
}

bool Screen::wants(std::string_view part) const {
    const auto parts = call.request.headers.get("x-actio-parts");
    if (parts.empty()) return true;
    for (const auto& wanted : portus::split(parts, ' ')) if (wanted == part) return true;
    return false;
}

std::string Screen::returnTo(const std::string& path) const {
    const auto from = field("return");
    return from == path || from.starts_with(path + '?') ? from : path;
}

portus::Reply Screen::go(const std::string& address) {
    // Never leaves this site, whatever a form sent.
    const auto target = address.starts_with('/') ? Link(address).str() : std::string("#");
    return {303, "", {{"Location", target == "#" ? "/" : target}, {"Cache-Control", "no-store"}}};
}

portus::Reply Screen::show(const Page& page) const {
    const auto theme = chosenTheme(call);
    const auto css = page.stylesheet.empty() ? Html() : html(R"(<link rel="stylesheet" href="/{}">)", page.stylesheet);
    Html scripts;
    for (const auto& script : page.scripts) scripts += html(R"(<script src="/{}" defer></script>)", script);
    const auto head = html(R"(<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0, viewport-fit=cover">
<meta name="theme-color" content="#2a6df4">
<title>{} - Actio</title>
<link rel="icon" type="image/svg+xml" href="/favicon.svg">
<link rel="apple-touch-icon" href="/apple-touch-icon.png">
<link rel="manifest" href="/manifest.webmanifest">
<link rel="stylesheet" href="/ui.css">
{}
<script src="/ui.js" defer></script>
{}
</head>)", page.title, css, scripts);
    const auto body = html(R"(<body>
<div class="layout-root" data-screen="{}">
<a class="skip-link" href="#main-content">本文へ移動</a>
{}
<main id="main-content" class="main-content" tabindex="-1">
<div id="ui-error" class="message error sticky-message" role="alert" hidden></div>
<div id="ui-resume" class="message sticky-message" role="status" hidden>接続の更新が必要です。入力内容を保存してから画面を更新してください。 <a href="{}">画面を更新</a></div>
{}
</main>
</div>
</body>)", page.address, menuAround(call, page.menu), Link(page.address), page.body);
    const auto whole = theme.empty() ? html(R"(<!doctype html><html lang="ja">{}{}</html>)", head, body)
                                     : html(R"(<!doctype html><html lang="ja" data-theme="{}">{}{}</html>)", theme, head, body);
    return portus::html(whole.str(), page.status, {{"Cache-Control", "no-store"}});
}

// A form writes each byte of Japanese text as three characters, so what the API takes in 1 MiB needs three as a form.
constexpr std::size_t form_limit = 4 * 1024 * 1024;

Screens::Screens(Area& area) : area_(area), dispatch_(Dispatch::attach(area)) {
    area.configure([](portus::HttpServerOptions& options) {
        options.max_route_body_bytes = std::max(options.max_route_body_bytes.value_or(0), form_limit);
        // Not the API's old answer to a large body, which speaks of a failure of the server.
        for (auto& route : options.routes) if (route.max_body_bytes == form_limit) route.body_too_large = options.body_too_large;
    });
}

void Screens::json(std::string path, std::function<portus::Reply(Screen&, const portus::Json&)> handler) {
    area_.route("POST", std::move(path), Guard::open(), [handler = std::move(handler), dispatch = dispatch_](HttpCall& call) {
        if (call.principal.anonymous()) throw HttpReject(401, "unauthorized");
        // The type makes a browser ask before another site may send it, and the sender's name is checked as well.
        if (!sentFromHere(call.request.headers) || !portus::to_lower(call.request.headers.get("content-type")).starts_with("application/json"))
            throw HttpReject(403, "not_from_this_site");
        const auto ask = call.bodyOrNull();
        if (!ask.is_object()) throw HttpReject(400, "invalid_body");
        Screen screen(call, *dispatch);
        return handler(screen, ask);
    }, {.timeout = std::chrono::seconds(30), .maxBodyBytes = 256 * 1024});
}

void Screens::add(const char* method, std::string path, ScreenHandler handler) {
    const bool form = std::string_view(method) == "POST";
    area_.route(method, std::move(path), Guard::open(),
        [handler = std::move(handler), dispatch = dispatch_, form](HttpCall& call) {
            if (call.principal.anonymous()) return Screen::go("/login");
            if (form && !sentFromHere(call.request.headers)) throw HttpReject(403, "この操作は Actio の画面から行ってください");
            Screen screen(call, *dispatch);
            return handler(screen);
        }, {.timeout = std::chrono::seconds(30), .maxBodyBytes = form ? std::optional(form_limit) : std::nullopt});
}
}
