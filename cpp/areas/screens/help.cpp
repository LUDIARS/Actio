// /help: the documentation with its search, and the help window the other pages open.
#include "help.hpp"
#include <algorithm>
#include "help_data.hpp"
#include "portus/util.hpp"
#include "screen.hpp"

namespace actio::screens {
namespace {
using help::Module;
using help::Topic;

int level(std::string_view role) { return role == "admin" ? 3 : role == "group_leader" ? 2 : 1; }

template<class Entry>
bool readable(const Entry& entry, const Principal& reader) { return entry.role.empty() || level(reader.role) >= level(entry.role); }

const Module* moduleFor(std::string_view id, const Principal& reader) {
    const auto found = std::ranges::find(help::modules(), id, &Module::id);
    return found == help::modules().end() || !readable(*found, reader) ? nullptr : &*found;
}

Html paragraphs(const Topic& topic) {
    Html all;
    for (const auto& text : topic.content) all += html(R"(<p>{}</p>)", text);
    return all;
}

Html stepList(const Topic& topic, bool labelled) {
    if (topic.steps.empty()) return {};
    Html all;
    int number = 0;
    for (const auto& [title, text] : topic.steps)
        all += html(R"(<div class="help-step"><div class="help-step-number">{}</div><div><div class="help-step-title">{}</div><div class="help-step-desc">{}</div></div></div>)",
            ++number, title, text);
    return html(R"(<div class="help-steps">{}{}</div>)", labelled ? html(R"(<div class="help-steps-label">操作手順</div>)") : Html(), all);
}

// ---- The window ----
Html accordion(const Topic& topic, const Principal& reader) {
    Html children;
    for (const auto& child : topic.children) {
        if (readable(child, reader))
            children += html(R"(<details class="help-child-topic"><summary class="help-child-header">{}</summary><div class="help-child-body">{}</div></details>)",
                child.title, paragraphs(child));
    }
    if (!children.empty()) children = html(R"(<div class="help-children">{}</div>)", children);
    return html(R"(<details class="help-accordion" name="help-topic"><summary class="help-accordion-header">{}</summary><div class="help-accordion-body"><p class="help-accordion-summary">{}</p>{}{}{}</div></details>)",
        topic.title, topic.summary, paragraphs(topic), stepList(topic, false), children);
}

// ---- The page ----
Html card(const Topic& topic, const Principal& reader, std::string_view opened, bool child) {
    Html children, tutorial;
    for (const auto& one : topic.children) if (readable(one, reader)) children += card(one, reader, opened, true);
    if (!children.empty()) children = html(R"(<div class="help-details"><div class="help-details-label">詳細トピック</div><div class="flex-col">{}</div></div>)", children);
    // No tutorial exists yet, so every one is announced.
    if (!topic.tutorial.empty()) tutorial = html(R"(<div class="help-tutorial">チュートリアル準備中 (ID: {})</div>)", topic.tutorial);
    return html(R"(<details class="card help-topic-card{}" id="topic-{}" {}><summary class="help-topic-card-header"><div><div class="help-topic-title">{}</div><div class="help-topic-summary">{}</div></div></summary><div class="help-topic-card-body">{}{}{}{}</div></details>)",
        child ? " help-topic-card--child" : "", topic.id, open(topic.id == opened), topic.title, topic.summary, paragraphs(topic),
        stepList(topic, true), tutorial, children);
}

bool mentions(const Topic& topic, std::string_view wanted) {
    const auto in = [&](std::string_view text) { return portus::to_lower(text).contains(wanted); };
    return in(topic.title) || in(topic.summary) || std::ranges::any_of(topic.content, in);
}

struct Hits { Html rows; int count = 0; };

void search(Hits& hits, const Module& module, const std::vector<Topic>& topics, const Topic* parent, std::string_view wanted, const Principal& reader) {
    for (const auto& topic : topics) {
        if (!readable(topic, reader)) continue;
        if (mentions(topic, wanted)) {
            ++hits.count;
            hits.rows += html(R"(<a class="help-search-result card" href="/help?module={}&amp;topic={}" data-swap="help-search help-results"><div class="help-result-place"><span class="badge blue">{}</span>{}</div><div class="help-result-title">{}</div><div class="help-topic-summary">{}</div></a>)",
                module.id, topic.id, module.title, parent ? html(R"(<span>{} &gt;</span>)", parent->title) : Html(), topic.title, topic.summary);
        }
        search(hits, module, topic.children, &topic, wanted, reader);
    }
}

Html results(const std::string& typed, const Principal& reader) {
    Hits hits;
    for (const auto& module : help::modules())
        if (readable(module, reader)) search(hits, module, module.topics, nullptr, portus::to_lower(typed), reader);
    return html(R"(<div class="help-count">{} 件の検索結果</div>{}<div class="flex-col help-hits">{}</div>)", hits.count,
        hits.count ? Html() : html(R"(<div class="empty-state"><p>「{}」に一致するヘルプ記事が見つかりませんでした。</p></div>)", typed), hits.rows);
}

Html library(const Module* chosen, std::string_view opened, const Principal& reader) {
    Html list, topics;
    for (const auto& module : help::modules()) {
        if (!readable(module, reader)) continue;
        const bool active = &module == chosen;
        // Pressing the open one closes it.
        list += html(R"(<a class="help-module-card card{}" id="help-module-{}" href="{}" data-swap="help-search help-results"><div class="help-module-icon">{}</div><div><div class="help-module-title">{}</div><div class="help-module-text">{}</div></div></a>)",
            active ? " help-module-card--active" : "", module.id, Link(active ? "/help" : withQuery("/help", "module", module.id)),
            module.icon, module.title, module.description);
    }
    if (chosen) for (const auto& topic : chosen->topics) if (readable(topic, reader)) topics += card(topic, reader, opened, false);
    return html(R"(<div class="help-page-layout"><div class="help-module-list">{}</div><div class="help-topic-area">{}</div></div>)", list,
        chosen ? html(R"(<h2 class="help-chosen">{}</h2><div class="flex-col">{}</div>)", chosen->title, topics)
               : html(R"(<div class="empty-state"><p>左のメニューからモジュールを選択してください</p></div>)"));
}

portus::Reply showHelp(Screen& screen) {
    const auto& reader = screen.call.principal;
    const auto typed = screen.field("q"), opened = screen.field("topic");
    const auto* chosen = moduleFor(screen.field("module"), reader);
    const auto id = chosen ? chosen->id : std::string_view();
    const bool searching = !portus::trim(typed).empty();
    const auto body = html(R"(<div class="page-header"><h1>ヘルプ・ドキュメント</h1><p>Actio の操作方法とワークフローガイド</p></div>
<form id="help-search" class="help-search" role="search" action="/help" data-swap="help-results"><input type="hidden" name="module" value="{}"><input type="text" id="help-q" name="q" aria-label="ヘルプを検索" placeholder="ヘルプを検索..." value="{}" data-typing></form>
<div id="help-results">{}</div>)", id, typed, searching ? results(typed, reader) : library(chosen, opened, reader));
    auto address = withQuery(withQuery("/help", "module", id), "q", searching ? typed : std::string());
    return screen.show({"ヘルプ", "/help", withQuery(address, "topic", chosen && !searching ? opened : std::string()), "help.css", body});
}
}

Html helpButton(const Principal& reader, std::string_view path) {
    const auto page = std::ranges::find(help::pages(), path, &help::PageHelp::path);
    if (page == help::pages().end()) return {};
    Html main, others;
    if (const auto* module = moduleFor(page->module, reader)) {
        for (const auto& topic : module->topics) {
            if (!readable(topic, reader)) continue;
            if (topic.id == page->topic)
                main = html(R"(<div class="help-topic-detail"><h4>{}</h4>{}{}</div>)", topic.title, paragraphs(topic), stepList(topic, true));
            else others += accordion(topic, reader);
        }
        others = html(R"(<div class="help-other-topics"><div class="help-section-label">{} の他のトピック</div>{}</div>)", module->title, others);
    }
    // The browser itself opens and closes a popover, also with Escape or a press outside.
    return html(R"(<button type="button" class="help-trigger-btn" popovertarget="help-window" title="ヘルプを表示" aria-label="ヘルプ">?</button>
<div id="help-window" class="help-overlay-panel" popover role="dialog" aria-label="ヘルプ">
<div class="help-overlay-header"><h3>ヘルプ</h3><button type="button" class="help-overlay-close" popovertarget="help-window" popovertargetaction="hide" aria-label="閉じる">×</button></div>
<div class="help-overlay-body"><div class="help-quick-tip"><div class="help-quick-tip-label">このページについて</div><p>{}</p></div>{}{}
<div class="help-footer-link"><a href="/help">すべてのヘルプドキュメントを見る →</a></div></div></div>)", page->tip, main, others);
}

void addHelpScreen(Screens& screens) { screens.get("/help", showHelp); }
}
