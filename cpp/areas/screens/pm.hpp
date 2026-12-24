// Domain: web-frontend
#pragma once
// What the project management screens share: their words, and how they write values.
#include <array>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include "screen.hpp"

// A refused change answers a swapping browser with the message alone, so what was typed stays. In data-swap the message
// comes after the part that holds it: the browser moves the new parts one by one, and would take it out of the other.
namespace actio::screens::pm {
using portus::Json;
using Word = std::pair<std::string_view, std::string_view>;

inline constexpr std::array<Word, 4> statuses{{{"open", "未着手"}, {"in_progress", "進行中"}, {"review", "レビュー中"}, {"closed", "完了"}}};

// The label of a value, or the value itself when it has none.
std::string wordFor(std::span<const Word> words, const Json& value);
std::string priorityWord(const Json& task);
// A value as the reader sees it: a list with commas, and "-" for nothing.
std::string shown(const Json& value);
// Hours as "1.5h", or "-" when nobody estimated.
std::string hours(const Json& value);
// "2026/12/3 9:05:07" in Japan time, or "未同期" before the first synchronization.
std::string syncedAt(const Json& iso);
// Number.prototype.toFixed(1).
std::string oneDecimal(double value);
// Math.round(value * 100) + "%".
int percent(const Json& rate);

std::string projectAddress(std::string_view id);
std::string projectApi(std::string_view id);
// The page when its data cannot be read.
portus::Reply failed(const Screen& screen, const std::string& address, const Answer& answer);

// The window over the task list. `address` is the page below it.
Html taskWindow(const Screen& screen, const std::string& project, const std::string& status, const std::string& address);

void addDashboard(Screens& screens);
void addProject(Screens& screens);
void addTask(Screens& screens);
void addAnalytics(Screens& screens);
}
