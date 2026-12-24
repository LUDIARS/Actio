// Domain: web-frontend
// /profile keeps working without Cernere, and never saves what it could not read.
#include "stand_in.hpp"

namespace {
using namespace screen_test;

void answer() {
    api = {};
    api.answers["GET /api/profile/me"] = {200, Json::object({{"profile", Json::object({{"displayName", "表示 \"名\""}, {"bio", "\n<b>先頭</b>"}})}})};
    api.answers["GET /api/groups/my"] = {200, Json::object({{"groups", Json::array({Json::object({{"id", "g/1"}, {"name", "班 <1>"}}), Json::object({{"id", "g2"}, {"name", "班 2"}})})}})};
    api.answers["GET /api/profile/me/roles"] = {200, Json::object({{"roles", Json::array({Json::object({{"groupId", "g/1"}, {"roleName", "PM"}}),
        Json::object({{"groupId", "g/1"}, {"roleName", "<設計>"}})})}})};
}

void shows(const Client& screens) {
    answer();
    const auto page = open(screens, "/profile?notice=saved");
    require(page.status == 200 && has(page, "&lt;i&gt;名前&lt;/i&gt;") && has(page, "me@example.test") && has(page, "プロフィールを保存しました"), "the reader is missing");
    require(has(page, "value=\"表示 &quot;名&quot;\"") && has(page, ">\n\n&lt;b&gt;先頭"), "the stored text changed");
    require(has(page, "<span>PM</span><span>&lt;設計&gt;</span>") && has(page, "ロール未設定") && has(page, "href=\"/profile?edit=g%2F1\""), "the roles are wrong");
    api.asked.clear();
    const auto edit = open(screens, "/profile?edit=g%2F1", "profile-groups");
    require(has(edit, "action=\"/profile/roles/g%2F1\"") && has(edit, "value=\"PM, &lt;設計&gt;\"") && has(edit, "href=\"/profile?edit=g2\""), "the roles cannot be edited");
    require(!asked("GET /api/profile/me"), "editing roles read the profile");
}

void livesWithoutCernere(const Client& screens) {
    answer();
    api.answers["GET /api/profile/me"] = {502, Json::object({{"error", "fetch failed"}})};
    const auto page = open(screens, "/profile");
    require(page.status == 200 && has(page, "プロフィールを読み込めませんでした: fetch failed") && !has(page, "name=\"bio\""), "an empty form could erase the profile");
    require(has(page, "<span>PM</span>"), "the roles went with the profile");
}

void saves(const Client& screens) {
    answer();
    const auto saved = submit(screens, "/profile", "displayName=+%E5%90%8D+&bio=%E8%87%AA%E5%B7%B1");
    require(saved.status == 303 && header(saved, "location") == "/profile?notice=saved" && api.asked == std::vector<std::string>{"PUT /api/profile/me"}
        && api.sent == Json::object({{"bio", "自己"}, {"displayName", "名"}}), "the profile was saved differently");
    submit(screens, "/profile", "displayName=+&bio=");
    require(api.sent == Json::object({{"bio", ""}, {"displayName", nullptr}}), "an empty name is not null");
    api.answers["PUT /api/profile/me"] = {502, Json::object({{"error", "fetch failed"}})};
    const auto refused = submit(screens, "/profile", "displayName=n&bio=%3Ckept%3E");
    require(refused.status == 502 && has(refused, "role=\"alert\">fetch failed") && has(refused, "&lt;kept&gt;</textarea>") && has(refused, "value=\"n\""), "a refusal lost what was typed");
}

void savesRoles(const Client& screens) {
    answer();
    const auto saved = submit(screens, "/profile/roles/g%2F1", "roles=PM%2C+%2C+%E8%A8%AD%E8%A8%88+");
    require(header(saved, "location") == "/profile?notice=roles" && api.asked == std::vector<std::string>{"PUT /api/profile/me/roles/g%2F1"}
        && api.sent == Json::object({{"roles", Json::array({"PM", "設計"})}}), "the roles were saved differently");
    api.answers["PUT /api/profile/me/roles/g%2F1"] = {403, Json::object({{"error", "このグループのメンバーではありません"}})};
    const auto refused = submit(screens, "/profile/roles/g%2F1", "roles=a%2Ca");
    require(refused.status == 403 && has(refused, "メンバーではありません") && has(refused, "value=\"a,a\""), "a refusal lost the typed roles");
    api.asked.clear();
    require(submit(screens, "/profile/roles/g2", "roles=x", "cross-site").status == 403 && submit(screens, "/profile", "bio=x", "cross-site").status == 403 && api.asked.empty(),
        "another site's form was accepted");
}
}

int main() {
    return run([] {
        const auto screens = client();
        shows(screens);
        livesWithoutCernere(screens);
        saves(screens);
        savesRoles(screens);
    });
}
