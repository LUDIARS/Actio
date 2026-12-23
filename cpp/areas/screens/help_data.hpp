#pragma once
#include <string_view>
#include <vector>

namespace actio::screens::help {
struct Step { std::string_view title, text; };
// `role` is the lowest role that may read an entry, or empty.
struct Topic {
    std::string_view id, title, summary;
    std::vector<std::string_view> content;
    std::vector<Step> steps;
    std::string_view role, tutorial;
    std::vector<Topic> children;
};
struct Module {
    std::string_view id, title, description, icon, role;
    std::vector<Topic> topics;
};
// What the "?" of a page opens first.
struct PageHelp { std::string_view path, module, topic, tip; };

const std::vector<Module>& modules();
const std::vector<PageHelp>& pages();
}
