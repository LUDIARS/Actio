// Domain: web-frontend
#include "plain.hpp"
#include "menu.hpp"

namespace actio::screens {
portus::Reply showPlain(const HttpCall& call, const PlainPage& page) {
    const auto theme = chosenTheme(call);
    const auto inside = html(R"(<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0, viewport-fit=cover">
<meta name="theme-color" content="#2a6df4">
<title>{} - Actio</title>
<link rel="icon" type="image/svg+xml" href="/favicon.svg">
<link rel="apple-touch-icon" href="/apple-touch-icon.png">
<link rel="stylesheet" href="/ui.css">
<link rel="stylesheet" href="/{}">{}
</head><body>{}</body>)", page.title, page.stylesheet,
        page.script ? html(R"(<script src="/ui.js" defer></script>)") : Html(), page.body);
    const auto whole = theme.empty() ? html(R"(<!doctype html><html lang="ja">{}</html>)", inside)
                                     : html(R"(<!doctype html><html lang="ja" data-theme="{}">{}</html>)", theme, inside);
    return portus::html(whole.str(), page.status, {{"Cache-Control", "no-store"}});
}
}
