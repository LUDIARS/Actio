#pragma once
// What every screen shares: its address, the menu around it, and how it reads and changes data.
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "actio/area.hpp"
#include "dispatch.hpp"
#include "html.hpp"

namespace actio::screens {
struct Page {
    std::string title;
    // The menu entry to mark, and the address the browser shows, both without a one-time notice.
    std::string menu, address;
    // A file in cpp/web/public next to ui.css, or empty.
    std::string stylesheet;
    Html body;
    int status = 200;
    // Scripts in cpp/web/public that this page needs besides ui.js.
    std::vector<std::string> scripts;
};

// The API's answer. `error` is empty when it succeeded.
struct Answer {
    portus::Json body;
    std::string error;
    int status = 200;
};

class Screen {
public:
    Screen(HttpCall& call, const Dispatch& dispatch);

    Answer get(const std::string& target) const { return ask("GET", target, nullptr); }
    Answer send(const std::string& method, const std::string& target, const portus::Json& body) const {
        return ask(method, target, &body);
    }
    // A field of a submitted form, or a value of the address for GET. Missing is empty.
    std::string field(std::string_view name) const;
    // Whether the browser asked for this part. It asks for the whole page when it loads one.
    bool wants(std::string_view part) const;
    portus::Reply show(const Page& page) const;
    // After a change: show the page again under its own address, so reloading never repeats the change.
    static portus::Reply go(const std::string& address);
    // The address of the page a form was sent from, when it is below `path`; otherwise `path`.
    std::string returnTo(const std::string& path) const;

    HttpCall& call;

private:
    Answer ask(const std::string& method, const std::string& target, const portus::Json* body) const;
    const Dispatch& dispatch_;
    const portus::Json fields_;
};

using ScreenHandler = std::function<portus::Reply(Screen&)>;

// Registers screens of one area. A POST must come from a form on this site.
class Screens {
public:
    explicit Screens(Area& area);
    void get(std::string path, ScreenHandler handler) { add("GET", std::move(path), std::move(handler)); }
    void post(std::string path, ScreenHandler handler) { add("POST", std::move(path), std::move(handler)); }
    // A script of this site sends and receives JSON. Refusals are JSON too: 401 for a stranger, 403 for another site.
    void json(std::string path, std::function<portus::Reply(Screen&, const portus::Json& ask)> handler);

private:
    void add(const char* method, std::string path, ScreenHandler handler);
    Area& area_;
    std::shared_ptr<Dispatch> dispatch_;
};

// Changes one value of an address: withQuery("/tasks?a=1", "b", "2"). An empty value removes it.
std::string withQuery(std::string address, std::string_view name, std::string_view value);
// "12/31(木) 18:00" and "2026-12-31T18:00" in Japan time, for reading and for <input type="datetime-local">.
std::string japanTime(std::string_view iso);
std::string japanInput(std::string_view iso);
std::string japanInput(std::int64_t milliseconds);

void addGroupScreens(Screens& screens);
void addMenuScreen(Screens& screens);
void addNotificationScreens(Screens& screens);
void addTaskScreens(Screens& screens);
void addAdminScreens(Screens& screens);
// Screens that are declared in cpp/web/public/ui instead of built here.
void addDeclaredScreens(Screens& screens);
void addDashboardScreen(Area& area, Screens& screens);
void addHelpScreen(Screens& screens);
void addProfileScreen(Screens& screens);
void addApiKeyScreen(Screens& screens);
void addPmScreens(Screens& screens);
void addChatScreens(Screens& screens);
void addPlanningScreens(Screens& screens);
void addGuidanceForms(Screens& screens);
void addLoginScreens(Area& area, Screens& screens);
}
