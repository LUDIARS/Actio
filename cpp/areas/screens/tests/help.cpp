// Domain: web-frontend
// /help shows each reader the texts for their role, and finds words in them.
#include "stand_in.hpp"
#include "../help.hpp"

namespace {
using namespace screen_test;

void showsWhatARoleMayRead() {
    const auto general = open(client(), "/help");
    require(general.status == 200 && has(general, "左のメニューからモジュールを選択してください") && has(general, "href=\"/help?module=schedule\""), "the help did not open");
    require(!has(general, "管理者機能"), "a reader sees the administrator's help");
    require(!has(open(client(), "/help?module=admin"), "システム設定</div>"), "an address opened the administrator's help");
    require(has(open(client(), "/help?q=%E3%82%A8%E3%82%AF%E3%82%B9%E3%83%9D%E3%83%BC%E3%83%88"), "0 件の検索結果"), "a search found the administrator's help");
    const auto admin = open(client("admin"), "/help?module=admin&topic=user-management");
    require(has(admin, "id=\"topic-user-management\" open>") && has(admin, "id=\"topic-system-settings\" >") && has(admin, "href=\"/help\" data-swap"), "a chosen topic is not open");
    require(has(admin, "チュートリアル準備中 (ID: user-management)"), "the tutorial note is missing");
}

void finds() {
    const auto reader = client("admin");
    const auto found = open(reader, "/help?q=webhook&module=schedule", "help-results");
    require(has(found, "件の検索結果") && has(found, "href=\"/help?module=notifications&amp;topic=notification-setup\""), "upper and lower case differ");
    require(has(found, "data-screen=\"/help?module=schedule&amp;q=webhook\""), "the search is not in the address");
    // カリキュラム, カレンダー, マイプラン, 教室, 日程調整, 祝日, 招待コード, 新規グループ
    for (const char* gone : {"%E3%82%AB%E3%83%AA%E3%82%AD%E3%83%A5%E3%83%A9%E3%83%A0", "%E3%82%AB%E3%83%AC%E3%83%B3%E3%83%80%E3%83%BC", "%E3%83%9E%E3%82%A4%E3%83%97%E3%83%A9%E3%83%B3",
                             "%E6%95%99%E5%AE%A4", "%E6%97%A5%E7%A8%8B%E8%AA%BF%E6%95%B4", "%E7%A5%9D%E6%97%A5",
                             "%E6%8B%9B%E5%BE%85%E3%82%B3%E3%83%BC%E3%83%89", "%E6%96%B0%E8%A6%8F%E3%82%B0%E3%83%AB%E3%83%BC%E3%83%97"})
        require(has(open(reader, std::string("/help?q=") + gone), "0 件の検索結果"), "the help explains a feature that no longer exists");
    const auto nothing = open(reader, "/help?q=%3Cscript%3E");
    require(has(nothing, "0 件の検索結果") && has(nothing, "「&lt;script&gt;」に一致する") && !has(nothing, "<script>"), "a search word became markup");
    require(!has(open(reader, "/help?q=+"), "件の検索結果"), "a blank search looked for something");
}

void opensAWindow() {
    actio::Principal reader;
    const auto window = actio::screens::helpButton(reader, "/").str();
    require(window.contains("popovertarget=\"help-window\"") && window.contains("<h4>Actio とは</h4>") && window.contains("はじめに の他のトピック")
        && window.contains("<summary class=\"help-accordion-header\">ユーザー権限について</summary>"), "the window misses a text");
    require(!window.contains("<summary class=\"help-accordion-header\">Actio とは"), "the window repeats its topic");
    const auto alone = actio::screens::helpButton(reader, "/groups").str();
    require(alone.contains("<h4>グループスケジュール</h4>") && !alone.contains("他のトピック"), "a heading stands over nothing");
    require(!alone.contains("招待コード") && alone.contains("ID を入力すると参加できます"), "the window explains a way to join that does not exist");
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
