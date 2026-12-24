// Domain: web-frontend
// /admin/db: read-only look at one table, 50 rows at a time.
#include <algorithm>
#include <charconv>
#include "admin.hpp"
#include "portus/util.hpp"

namespace actio::screens {
namespace {
using portus::Json;
constexpr std::int64_t page_rows = 50;
constexpr const char* path = "/admin/db";

// A cell shows one line. A longer value would only make the page heavy, twice.
std::string shorten(std::string text, std::size_t limit) {
    if (text.size() <= limit) return text;
    while (limit && (static_cast<unsigned char>(text[limit]) & 0xc0) == 0x80) --limit;
    text.resize(limit);
    return text + "…";
}

std::string cellText(const Json& value) {
    return value.is_null() ? "NULL" : value.is_string() ? value.as_string() : value.dump();
}

Html rowsOf(const Json& page, const std::string& table, std::int64_t offset) {
    Html heads, rows;
    const auto& columns = page.at("columns").items();
    for (const auto& column : columns) heads += html(R"(<th>{}</th>)", column.as_string());
    for (const auto& row : page.at("rows").items()) {
        Html cells;
        for (const auto& column : columns) {
            const auto text = cellText(row.at(column.as_string()));
            cells += html(R"(<td title="{}">{}</td>)", shorten(text, 1000), shorten(text, 200));
        }
        rows += html(R"(<tr>{}</tr>)", cells);
    }
    if (rows.empty()) rows = html(R"(<tr><td class="empty-state" colspan="{}">データがありません</td></tr>)", columns.size());
    const auto total = static_cast<std::int64_t>(page.at("totalRows").as_number());
    Html pages;
    if (total > page_rows) {
        const auto step = [&](std::int64_t to, std::string_view label) {
            if (to < 0 || to >= total) return html(R"(<button type="button" disabled>{}</button>)", label);
            return html(R"(<a class="button" role="button" href="{}" data-swap="db-error db-tables db-rows">{}</a>)",
                Link(withQuery(withQuery(path, "table", table), "offset", to ? std::to_string(to) : "")), label);
        };
        pages = html(R"(<div class="db-pages">{}<span class="note">{} / {}</span>{}</div>)", step(offset - page_rows, "前へ"),
            offset / page_rows + 1, (total + page_rows - 1) / page_rows, step(offset + page_rows, "次へ"));
    }
    return html(R"(<div class="db-title"><h2>{} <span class="note">({} 件)</span></h2>{}</div><div class="admin-scroll"><table class="db-table"><thead><tr>{}</tr></thead><tbody>{}</tbody></table></div>)",
        table, total, pages, heads, rows);
}

portus::Reply index(Screen& screen) {
    const auto table = screen.field("table");
    // Whole pages only, so that every address shows what its page number says.
    const auto typed = screen.field("offset");
    std::int64_t offset = 0;
    std::from_chars(typed.data(), typed.data() + typed.size(), offset);
    offset = std::max<std::int64_t>(offset, 0) / page_rows * page_rows;
    const auto tables = screen.get("/api/admin/db/tables");
    auto error = tables.error;
    auto status = tables.status;
    Html names, rows;
    for (const auto& one : tables.body.at("tables").items()) {
        const auto& name = one.as_string();
        names += html(R"(<a class="button{}" role="button" href="{}" data-swap="db-error db-tables db-rows">{}</a>)", name == table ? " primary" : "",
            Link(withQuery(path, "table", name)), name);
    }
    if (!table.empty()) {
        const auto page = screen.get("/api/admin/db/tables/" + portus::percent_encode_component(table) + "?limit=" + std::to_string(page_rows)
                                     + "&offset=" + std::to_string(offset));
        if (page.error.empty()) rows = rowsOf(page.body, table, offset);
        else { error = page.error; status = page.status; }
    }
    const auto body = html(R"(<div class="db-page"><h1>DB Viewer (テスト用)</h1>{}<section id="db-tables"><h2 class="note">テーブル一覧 ({})</h2><div class="db-names">{}</div></section><section id="db-rows">{}</section></div>)",
        refusal("db-error", error), tables.body.at("tables").items().size(), names, rows);
    return screen.show({"DB Viewer", path, withQuery(withQuery(path, "table", table), "offset", offset ? std::to_string(offset) : ""), "admin.css", body, status});
}
}

void addDatabaseScreen(Screens& screens) { screens.get(path, forAdmins("DB Viewer", path, index)); }
}
