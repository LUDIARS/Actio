// Domain: external-modules
// The input declarations answer with zod 4.3.6's messages, output order and accepted values.
#include "input/shape.hpp"
#include "fakes.hpp"
#include "input/js_order.hpp"
#include "input/js_text.hpp"

namespace {
using namespace actio::plansupport;
using namespace actio::plansupport::shape;
using fakes::require;
using portus::Json;

std::string outcome(const Type& type, std::optional<Json> value) {
    try {
        return parse(type, std::move(value)).dump();
    } catch (const Mismatch& mismatch) {
        return mismatch.what();
    }
}
void expect(const Type& type, const char* input, const std::string& expected) {
    const auto actual = outcome(type, Json::parse(input));
    require(actual == expected, std::string(input) + " => " + actual);
}

// Every expected text below was printed by zod 4.3.6.
void checkMessages() {
    expect(text().min(1), "[]", "Invalid input: expected string, received array; Too small: expected array to have >=1 items");
    expect(text().trim().min(1).max(2), "\"   \"", "Too small: expected string to have >=1 characters");
    expect(text().trim().max(2), "\"  a  \"", "\"a\"");
    expect(text().max(1), "\"😀\"", "Too big: expected string to have <=1 characters");
    expect(number().integer().positive(), "1.5", "Invalid input: expected int, received number");
    expect(number().integer().positive(), "-1", "Too small: expected number to be >0");
    expect(number().integer().positive(), "1e300", "Too big: expected int to be <=9007199254740991");
    expect(array(text()).max(1), "[1,2]", "Invalid input: expected string, received number; Invalid input: expected string, received number; "
        "Too big: expected array to have <=1 items");
    expect(oneOf({"a", "b"}), "1", "Invalid option: expected one of \"a\"|\"b\"");
    expect(record(text()), "[]", "Invalid input: expected record, received array");
    expect(either({boolean(), number()}), "\"x\"", "Invalid input");
    expect(instant(), "\"2026-01-01\"", "Invalid ISO datetime");
    const auto strict = object({{"b", text().optional()}, {"a", text()}}, Extra::Reject);
    expect(strict, R"({"z":1,"y":2,"a":"x"})", "Unrecognized keys: \"z\", \"y\"");
    expect(strict, R"({"b":null,"q":1})", "Invalid input: expected string, received null; Invalid input: expected string, received undefined; "
        "Unrecognized key: \"q\"");
    expect(object({{"b", text().optional()}, {"a", text()}}, Extra::Keep), R"({"z":1,"a":"q","2":3,"b":"e"})", R"({"2":3,"b":"e","a":"q","z":1})");
    expect(object({{"n", text().withDefault("d")}, {"m", number().nullable()}}), R"({"m":null,"drop":1})", R"({"n":"d","m":null})");
    const auto action = tagged("action", {{"link", object({{"action", constant("link")}, {"a", text().trim().min(1)}}, Extra::Reject)}});
    expect(action, "null", "Invalid input: expected object, received null");
    expect(action, R"({"action":"zz"})", "Invalid input");
    expect(action, R"({"action":"link"})", "Invalid input: expected string, received undefined");
    // A refinement waits for a well-typed value but not for a mere bound.
    const auto refined = array(text().max(1)).refine([](const Json&) { return false; }, "refined");
    expect(refined, "[1]", "Invalid input: expected string, received number");
    expect(refined, "[\"ab\"]", "Too big: expected string to have <=1 characters; refined");
}

void checkText() {
    require(oneLine(" \xc2\xa0" "a\n\t　b\xef\xbb\xbf") == "a b" && jsTrim("　 a b\n") == "a b" && jsTrim(" \n").empty(), "whitespace");
    require(clipCodePoints("😀😀😀", 2) == "😀😀…" && clipCodePoints("ab", 2) == "ab", "clip");
    require(jsNumber(" 50 ") == 50 && jsNumber("") == 0 && jsNumber("0x10") == 16 && jsNumber("1e2") == 100 && jsNumber(".5") == .5
        && jsNumber("5.") == 5 && jsNumber("-0b1") == std::nullopt && !jsNumber("1x") && !jsNumber("inf") && !jsNumber("+")
        && !jsNumber("0x") && jsNumber("0B11") == 3, "number");
    require(isoInstant("1970-01-01T00:00Z") == 0 && isoInstant("2024-02-29T23:59:59.9999+09:00") == 1709218799999
        && isoInstant("1969-12-31T23:59:59.5-00:00") == -500 && !isoInstant("2026-02-29T00:00:00Z") && !isoInstant("2026-01-01T00:00:00")
        && !isoInstant("2026-01-01T24:00:00Z") && !isoInstant("2026-01-01T00:00:00.Z") && !isoInstant("2026-01-01t00:00:00Z")
        && !isoInstant("2026-01-01T00:00:00+0900") && !isoInstant("2026-01-01T00:00:60Z") && !isoInstant(""), "instant");
    require(localeCompare("w2", "W3") < 0 && localeCompare("a", "B") < 0 && localeCompare("a-1", "a1") < 0 && localeCompare("x", "x") == 0, "collation");
}
}

int main() { return fakes::run("shape", checkMessages) | fakes::run("text", checkText); }
