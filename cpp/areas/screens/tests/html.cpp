// Domain: web-frontend
// The template reader and the escaping. Everything it refuses would otherwise be found by a browser.
#include <cstdio>
#include <exception>
#include <stdexcept>
#include "../html.hpp"

namespace {
using namespace actio::screens;

template<std::size_t Count> consteval bool refuses(std::string_view source) {
    std::array<markup::Place, Count> places{};
    return markup::read(source, places) != nullptr;
}
static_assert(!refuses<0>("<!doctype html><p class=\"a\">x<br></p>"));
static_assert(!refuses<2>("<a href=\"/t/{}\">{}</a>"));
static_assert(!refuses<1>("<input type=\"text\" {}>"));
static_assert(refuses<0>("<p>x"), "a tag left open");
static_assert(refuses<0>("<p><b>x</p></b>"), "tags that cross");
static_assert(refuses<0>("<p class=a>x</p>"), "an unquoted attribute");
static_assert(refuses<0>("<p class='a'>x</p>"), "a single-quoted attribute");
static_assert(refuses<0>("<button onclick=\"go()\">x</button>"), "an event handler");
static_assert(refuses<1>("<script>{}</script>"), "a value inside a script");
static_assert(refuses<1>("<p style=\"color:{}\">x</p>"), "a value inside a style");
static_assert(refuses<1>("<a href=\"javascript:{}\">x</a>"), "a value inside another scheme");
static_assert(refuses<1>("<a href=\"//{}\">x</a>"), "a value that names a host");
static_assert(refuses<1>("<{}>x</p>"), "a value as a tag name");
static_assert(refuses<1>("<p {}=\"x\">x</p>"), "a value as an attribute name");
static_assert(refuses<1>("<p>{}{}</p>") && refuses<2>("<p>{}</p>"), "a wrong number of values");
static_assert(!markup::fits<std::string>(markup::Slot::link), "text as a whole address");
static_assert(!markup::fits<Html>(markup::Slot::attribute), "markup inside an attribute");
static_assert(!markup::fits<bool>(markup::Slot::text), "a truth value as text");

void require(const Html& made, std::string_view expected) {
    if (made.str() != expected) throw std::runtime_error("made " + made.str() + "\nnot  " + std::string(expected));
}
}

int main() try {
    const std::string hostile = "\"'><script>&amp;";
    require(html("<p title=\"{}\">{}</p>", hostile, hostile),
            "<p title=\"&quot;&#39;&gt;&lt;script&gt;&amp;amp;\">&quot;&#39;&gt;&lt;script&gt;&amp;amp;</p>");
    require(html("<a href=\"/tasks/{}/x?q={}\">{}</a>", "a/b?c", "d&e f", 3), "<a href=\"/tasks/a%2Fb%3Fc/x?q=d%26e%20f\">3</a>");
    require(html("<option {}>a</option>", selected(true)), "<option selected>a</option>");
    require(html("<option {}>a</option>", selected(false)), "<option >a</option>");
    for (const char* bad : {"javascript:alert(1)", " javascript:x", "JAVASCRIPT:x", "data:text/html,x", "//other.test/", "/\\other.test", "tasks", "", "/a\nb", "https://a b"})
        require(html("<a href=\"{}\">x</a>", Link(bad)), "<a href=\"#\">x</a>");
    require(html("<a href=\"{}\">x</a>", Link("https://example.test/?a=1&b=\"")), "<a href=\"https://example.test/?a=1&amp;b=&quot;\">x</a>");
    Html rows;
    for (const char* name : {"<a>", "b"}) rows += html("<li>{}</li>", name);
    require(html("<ul>{}</ul>", rows), "<ul><li>&lt;a&gt;</li><li>b</li></ul>");
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
