// Domain: web-frontend
// /admin/secrets: which secrets the process received. It never asks for a value, not even a masked one.
#include "admin.hpp"

namespace actio::screens {
namespace {
using portus::Json;
constexpr const char* path = "/admin/secrets";

portus::Reply render(const Screen& screen, std::string error, int status) {
    Html inside, rows;
    const auto state = screen.get("/api/secrets/status");
    if (!state.error.empty()) {
        error = state.error;
        status = state.status;
    } else if (!state.body.at("externalProviderEnabled").as_bool()) {
        inside = html(R"(<p>外部シークレットの取得は設定されていません。Vault を利用する場合は、受け取るキーを <code>ACTIO_SECRET_KEYS</code> に指定してください。</p>)");
    } else {
        const auto keys = screen.get("/api/secrets/keys");
        for (const auto& entry : keys.body.at("keys").items())
            rows += html(R"(<tr><td>{}</td><td>{}</td><td>{}</td></tr>)", entry.at("key").as_string(), entry.at("scope").as_string(),
                entry.at("hasValue").as_bool() ? "設定済み" : "空");
        if (!keys.error.empty()) { error = keys.error; status = keys.status; }
        inside = html(R"(<form method="post" action="/admin/secrets/refresh" data-swap="secrets-error secrets-keys"><input type="hidden" name="return"><button>シークレットを再取得</button></form>
<table class="table"><thead><tr><th>キー</th><th>スコープ</th><th>値</th></tr></thead><tbody>{}</tbody></table>{})", rows,
            rows.empty() && keys.error.empty() ? html(R"(<p>取得済みのキーはありません。</p>)") : Html());
    }
    const auto body = html(R"(<div class="admin-page"><h1>シークレット</h1><p class="admin-lead">Vault から受け取ったキーを確認できます。値の作成・変更・削除は取得元で行ってください。</p>{}<div id="secrets-keys">{}</div></div>)",
        refusal("secrets-error", error), inside);
    return screen.show({"シークレット", path, path, "admin.css", body, status});
}
}

void addSecretScreen(Screens& screens) {
    screens.get(path, forAdmins("シークレット", path, [](Screen& screen) { return render(screen, {}, 200); }));
    screens.post("/admin/secrets/refresh", forAdmins("シークレット", path, [](Screen& screen) {
        const auto answer = screen.send("POST", "/api/secrets/refresh", Json::object());
        if (answer.error.empty()) return Screen::go(path);
        return render(screen, "シークレットの再取得に失敗しました。取得元の設定を確認してください。", answer.status);
    }));
}
}
