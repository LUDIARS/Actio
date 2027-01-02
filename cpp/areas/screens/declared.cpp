// The page around a declared screen, and the door its script talks to. What the screen shows, in which order and with
// which words is in cpp/web/public/ui/*.json. Changing it needs no build: save the file and load the page again.
#include "front.hpp"
#include "portus/util.hpp"

namespace actio::screens {
void addDeclaredScreens(Screens& screens) {
    screens.get("/ui/tasks", [](Screen& screen) {
        return screen.show({.title = "タスク", .menu = "/ui/tasks", .address = "/ui/tasks", .stylesheet = "declared.css",
            .body = html(R"(<div id="declared" data-app="tasks" data-declared data-live="tasks.changed"><p class="note">読んでいます。</p><noscript><p>この画面には JavaScript が要ります。</p></noscript></div>)"),
            .scripts = {"declaration.js", "declarative-ui.js", "declared.js"}});
    });
    const auto door = std::make_shared<front::Door>(portus::now_ms);
    screens.json("/ui/v1/connect", [door](Screen& screen, const portus::Json& ask) { return door->connect(screen, ask); });
    screens.json("/ui/v1/sync", [door](Screen& screen, const portus::Json& ask) { return door->sync(screen, ask); });
    screens.json("/ui/v1/act", [door](Screen& screen, const portus::Json& ask) { return door->act(screen, ask); });
    screens.json("/ui/v1/close", [door](Screen& screen, const portus::Json& ask) { return door->close(screen, ask); });
}
}
