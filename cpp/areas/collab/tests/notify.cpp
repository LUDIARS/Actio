// Domain: notification-delivery
// Notification management: 400 against 401, one router under two roots, template rendering, and where secrets appear.
#include "contracts/apply_code_block_contract.hpp"
#include "contracts/create_webhook_contract.hpp"
#include "templates.hpp"
#include "tests/fixture.hpp"

#include <optional>

namespace {
using fixture::Json;
using fixture::require;

constexpr const char* roots[] = {"/api/m5", "/api/webhooks"};

void checkAnonymous() {
    fixture::App app;
    app.identity->principal = {};
    for (const std::string root : roots) {
        const std::pair<const char*, const char*> refused[] = {
            {"GET", "/notifications/preferences"}, {"PUT", "/notifications/preferences"}, {"GET", "/notifications/history"},
            {"DELETE", "/notifications/n"}, {"POST", "/notifications/n/read"}, {"POST", "/templates"}, {"PUT", "/templates/t"}, {"DELETE", "/templates/t"},
            {"GET", "/templates"}, {"GET", "/templates/t"}, {"POST", "/templates/preview"}};
        // The caller is checked before the body, so a broken one changes nothing.
        for (const auto& [method, path] : refused) app.expect(method, root + path, "{", 400, "Authentication required");
        app.expect("POST", root + "/webhooks", "{", 400, "invalid_json");
        app.expect("POST", root + "/webhooks", "{}", 401, "Authentication required");
        const std::pair<const char*, const char*> unauthorized[] = {{"GET", "/webhooks"}, {"PUT", "/webhooks/w"},
            {"DELETE", "/webhooks/w"}, {"POST", "/webhooks/w/rotate-secret"}, {"GET", "/webhooks/w/logs"}};
        for (const auto& [method, path] : unauthorized) app.expect(method, root + path, "{}", 401, "Authentication required");
        app.expect("POST", root + "/test-send", "{", 501, "no longer supported");
        app.expect("POST", root + "/webhooks/w/test", "", 501, "no longer supported");
    }
    require(app.pool->writes.empty(), "an anonymous caller wrote");
}

void checkOwnership() {
    fixture::App app;
    app.pool->answer = [](const portus::DbQuery& query, portus::DbResult& result) {
        const auto& p = query.params;
        if (query.sql.starts_with("SELECT user_id, title FROM notifications") && p.at(0) != "missing")
            result.append({p.at(0) == "mine" ? "me" : "other", "T"});
        if (query.sql.starts_with("SELECT created_by FROM webhook_endpoints") && p.at(0) != "missing")
            result.append({p.at(0) == "mine" ? "me" : "other"});
        if (query.sql.contains("webhook_endpoints") && query.sql.contains("RETURNING")) result.append({R"({"id":"w"})"});
        if (query.sql.starts_with("SELECT") && query.sql.contains("FROM notification_templates WHERE id") && p.at(0) != "missing")
            result.append({p.at(0) == "default" ? R"({"event":"e","isDefault":true,"createdBy":"me"})"
                : p.at(0) == "own" ? R"({"event":"e","isDefault":false,"createdBy":"me"})"
                                   : R"({"event":"e","isDefault":false,"createdBy":"other"})"});
        if (query.sql.starts_with("UPDATE notification_templates")) result.append({R"({"event":"e"})"});
    };
    const std::string root = roots[0];
    app.expect("DELETE", root + "/notifications/missing", "", 404, "Notification not found");
    app.expect("DELETE", root + "/notifications/foreign", "", 403, "Forbidden");
    app.expect("POST", root + "/notifications/missing/read", "", 404, "Notification not found");
    app.expect("POST", root + "/notifications/foreign/read", "", 403, "Forbidden");
    const std::pair<const char*, const char*> webhook[] = {{"PUT", ""}, {"DELETE", ""}, {"POST", "/rotate-secret"}, {"GET", "/logs"}};
    for (const auto& [method, path] : webhook) {
        app.expect(method, root + "/webhooks/missing" + path, "{}", 404, "Webhook not found");
        app.expect(method, root + "/webhooks/foreign" + path, "{}", 403, "Forbidden");
    }
    app.expect("DELETE", root + "/templates/default", "", 400, "Cannot delete default template");
    for (const auto* method : {"PUT", "DELETE"}) {
        app.expect(method, root + "/templates/missing", "{", 404, "Template not found");
        app.expect(method, root + "/templates/foreign", "{", 403, "Forbidden");
    }
    require(app.pool->writes.empty(), "a refused change wrote");
    app.expect("POST", root + "/notifications/mine/read", "", 200, "Marked as read");
    for (const auto& [method, path] : webhook) app.expect(method, root + "/webhooks/mine" + path, "{}", 200, "");
    app.expect("DELETE", root + "/notifications/mine", "", 200, "Notification deleted");
    app.expect("DELETE", root + "/templates/own", "", 200, "Template deleted");
    app.identity->principal.role = "admin";
    app.expect("PUT", root + "/templates/foreign", R"({"title":"t"})", 200, "");
    app.expect("POST", root + "/notifications/foreign/read", "", 200, "Marked as read");
    for (const auto& [method, path] : webhook) app.expect(method, root + "/webhooks/foreign" + path, "{}", 200, "");
    app.expect("DELETE", root + "/notifications/foreign", "", 200, "Notification deleted");
    require(app.log->lines == std::vector<std::string>{"me|Unknown|通知削除|通知「T」を削除しました",
        "me|Unknown|テンプレート削除|通知テンプレート「e」を削除しました",
        "me|Unknown|テンプレート更新|通知テンプレート「e」を更新しました", "me|Unknown|通知削除|通知「T」を削除しました"},
        "activity log differs");
}

void checkSettings() {
    fixture::App app;
    std::vector<std::optional<std::string>> written;
    bool stored = false;
    app.pool->answer = [&](const portus::DbQuery& query, portus::DbResult& result) {
        if (query.sql.starts_with("SELECT id FROM notification_preferences")) {
            if (stored) result.append({"p"});
            return;
        }
        written.clear();
        for (const auto& value : query.params) written.push_back(value ? std::optional<std::string>(*value) : std::nullopt);
        result.append({R"({"id":"p"})"});
    };
    const auto path = std::string(roots[1]) + "/notifications/preferences";
    app.expect("PUT", path, R"({"channel":"email","reminder":{"dayBefore":false,"beforeMinutes":0}})", 201, "p");
    require(written.at(1) == "[]" && written.at(2) == "false" && !written.at(3) && written.at(7) == "0", "new settings differ");
    stored = true;
    app.expect("PUT", path, R"({"channel":"email","enabledEvents":null,"reminder":null})", 200, "p");
    for (std::size_t i = 1; i < written.size(); ++i) require(!written.at(i), "null replaced a stored value");
    app.expect("PUT", path, R"({"channel":"email","reminder":{"before":"yes"}})", 400, "before must be a boolean");
    app.expect("PUT", path, "{}", 500, "Internal server error");
    require(app.log->lines.size() == 2, "settings log differs");
}

void checkTemplates() {
    using actio::collab::substituteVars;
    const auto vars = [](const char* text) { return Json::parse(text); };
    require(substituteVars("{a}{a}-{b}{c}", vars(R"({"a":"x","b":null})")) == "xx-{c}", "substitution differs");
    const std::pair<const char*, const char*> days[] = {{"0", "月"}, {"6", "日"}, {"7", "7"}, {R"("3")", "木"}, {"null", "月"},
        {R"("")", "月"}, {R"("x")", "x"}, {"1.5", "1.5"}, {"true", "火"}, {"{}", "[object Object]"}};
    for (const auto& [value, label] : days)
        require(substituteVars("{day}", vars((std::string(R"({"day":)") + value + "}").c_str())) == label, value);
    // JavaScript's replaceAll reads $-patterns in the replacement.
    require(substituteVars("<{a}>", vars(R"({"a":"$$ $& $` $' $1 $"})")) == "<$ {a} < > $1 $>", "replacement patterns differ");
    // Earlier values are scanned again for later keys, and integer keys come first.
    require(substituteVars("{a}", vars(R"({"a":"{b}","b":"c"})")) == "c" && substituteVars("{b}{1}", vars(R"({"b":"{1}","1":"x"})")) == "{1}x",
        "substitution order differs");
    using actio::collab::applyCodeBlock;
    require(applyCodeBlock("b", "md", "slack") == "```\nb\n```" && applyCodeBlock("b", "md", "discord") == "```md\nb\n```"
        && applyCodeBlock("b", "md", "line") == "---\nb\n---" && applyCodeBlock("b", "", "generic") == "```\nb\n```", "code block differs");
    for (const std::string platform : {"line", "slack", "generic"})
        require(actio::contracts::apply_code_block.post(applyCodeBlock("b", "md", platform), "b", "md", platform), "C-145 differs");

    fixture::App app;
    const auto path = std::string(roots[0]) + "/templates/preview";
    app.expect("POST", path, R"({"event":"reservation.created"})", 200, R"("body":"月 1限 - A101")");
    app.expect("POST", path, R"({"event":"other","sampleData":{"b":1,"2":"x"}})", 200, R"("body":"{\"2\":\"x\",\"b\":1}")");
}

void checkWebhooks() {
    for (const std::string root : roots) {
        fixture::App app;
        std::vector<std::string> secrets;
        app.pool->answer = [&](const portus::DbQuery& query, portus::DbResult& result) {
            require(!query.sql.starts_with("SELECT") || !query.sql.contains("secret"), "a list reads the secret");
            if (query.sql.starts_with("INSERT INTO webhook_endpoints")) {
                require(query.params.at(4) == "me", "wrong creator");
                secrets.emplace_back(*query.params.at(3));
                result.append({R"({"id":"w"})"});
            } else if (query.sql.contains("created_by = $1")) {
                require(query.params.at(0) == "me", "another user's endpoints were listed");
                result.append({R"({"id":"w"})", "at", "w"});
            }
        };
        const auto created = Json::parse(app.send("POST", root + "/webhooks", R"({"url":"https://example.invalid"})").body);
        require(secrets.size() == 1 && created.at("secret") == Json(secrets.front()) && secrets.front().size() == 64, "secret differs");
        const auto connection = app.pool->acquire({});
        const actio::collab::Session db{*connection, {}};
        require(actio::contracts::create_webhook.post(created, db, "me", Json())
            && !actio::contracts::create_webhook.post(Json::object({{"id", "w"}}), db, "me", Json()), "C-146 differs");
        app.expect("GET", root + "/webhooks", "", 200, R"({"webhooks":[{"id":"w"}]})");
        app.expect("POST", root + "/webhooks", "{}", 500, R"({"error":"Internal server error"})");
    }
}
}

int main() {
    return fixture::run([] {
        checkAnonymous();
        checkOwnership();
        checkSettings();
        checkTemplates();
        checkWebhooks();
    });
}
