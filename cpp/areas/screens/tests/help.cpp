// /help shows each reader the texts for their role, and finds words in them.
#include "stand_in.hpp"
#include "../help.hpp"

namespace {
using namespace screen_test;

void showsWhatARoleMayRead() {
    const auto general = open(client(), "/help");
    require(general.status == 200 && has(general, "左のメニューからモジュールを選択してください") && has(general, "href=\"/help?module=schedule\""), "the help did not open");
    require(!has(general, "カリキュラム管理 (M1)") && !has(general, "管理者機能"), "a reader sees the administrator's help");
    require(!has(open(client(), "/help?module=curriculum"), "カリキュラム管理の流れ"), "an address opened the administrator's help");
    require(has(open(client(), "/help?q=%E5%AD%A6%E7%A7%91%E3%81%AE%E7%AE%A1%E7%90%86"), "0 件の検索結果"), "a search found the administrator's help");
    const auto admin = open(client("admin"), "/help?module=curriculum&topic=curriculum-overview");
    require(has(admin, "id=\"topic-curriculum-overview\" open>") && has(admin, "id=\"topic-schema-rooms\" >") && has(admin, "href=\"/help\" data-swap"), "a chosen topic is not open");
    require(has(admin, "チュートリアル準備中 (ID: curriculum-setup-flow)"), "the tutorial note is missing");
}

void finds() {
    const auto reader = client("admin");
    const auto found = open(reader, "/help?q=webhook&module=schedule", "help-results");
    require(has(found, "件の検索結果") && has(found, "href=\"/help?module=notifications&amp;topic=notification-setup\""), "upper and lower case differ");
    require(has(found, "data-screen=\"/help?module=schedule&amp;q=webhook\""), "the search is not in the address");
    require(has(open(reader, "/help?q=%E6%95%99%E5%AE%A4%E3%81%AE%E8%BF%BD%E5%8A%A0"), "<span>カリキュラム管理の流れ &gt;</span>"), "a detail does not say where it belongs");
    const auto nothing = open(reader, "/help?q=%3Cscript%3E");
    require(has(nothing, "0 件の検索結果") && has(nothing, "「&lt;script&gt;」に一致する") && !has(nothing, "<script>"), "a search word became markup");
    require(!has(open(reader, "/help?q=+"), "件の検索結果"), "a blank search looked for something");
}

void opensAWindow() {
    actio::Principal reader;
    const auto window = actio::screens::helpButton(reader, "/groups").str();
    require(window.contains("popovertarget=\"help-window\"") && window.contains("<h4>グループスケジュール</h4>") && window.contains("予定管理 の他のトピック")
        && window.contains("<summary class=\"help-accordion-header\">マイプランの使い方</summary>"), "the window misses a text");
    require(!window.contains("<summary class=\"help-accordion-header\">グループスケジュール"), "the window repeats its topic");
    require(actio::screens::helpButton(reader, "/tasks").empty(), "a page without help has a button");
}
}

int main() {
    return run([] {
        showsWhatARoleMayRead();
        finds();
        opensAWindow();
    });
}
