#pragma once
// Makes two runs comparable: what was generated during a run becomes a mark, exactly as scripts/cpp-parity/run.mjs did
// when the records were written.
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "portus/json.hpp"

namespace actio::replay {
// The UUIDs of a text in the order they stand there, each as {position, 36 characters}.
std::vector<std::pair<std::size_t, std::string_view>> uuids(std::string_view text);

class Normalizer {
public:
    // `since` is the start of the run in milliseconds. `known` replaces addresses that differ between runs.
    Normalizer(std::int64_t since, std::vector<std::pair<std::string, std::string>> known) : since_(since), known_(std::move(known)) {}
    // UUIDs become "<uuid 1>", "<uuid 2>" in the order they are first seen, times of the run become "<now>".
    portus::Json operator()(const portus::Json& value);

private:
    std::string text(std::string value);
    bool recent(double value) const;
    std::int64_t since_;
    std::vector<std::pair<std::string, std::string>> known_;
    std::map<std::string, std::string, std::less<>> seen_;
};

// Replaces the value at "tasks.*.fingerprint" by its type. Null and missing stay as they are.
void mask(portus::Json& value, std::string_view path);
// Fills "<<now+60000 iso>>" and its kin (iso, day, ms, s) into a record's text.
std::string placeTimes(std::string text, std::int64_t now);
// A request as the stand-ins recognize it, without the UUIDs and times that every run makes anew.
std::string loose(std::string_view text);
// The text of a value with its members in alphabetical order.
std::string canonical(const portus::Json& value);
// {digest, bytes} of a value whose record holds only that, because the value is large.
portus::Json digest(const portus::Json& value);
// Where the entries of `actual` stand once they follow the order of `expected`. Requests to other services leave from
// several threads at once, and which of two goes first differs from run to run.
std::vector<std::size_t> inOrderOf(std::span<const std::string> expected, std::span<const std::string> actual);
// One line per difference: where, what the record holds and what came instead.
std::vector<std::string> differences(const portus::Json& expected, const portus::Json& actual, const std::string& path = {});
}
