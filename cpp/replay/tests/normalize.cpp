// Domain: service-runtime
// What counts as the same answer: the marks must match the ones in the records.
#include "normalize.hpp"
#include <cstdio>
#include <stdexcept>
#include "portus/util.hpp"

namespace {
using namespace actio::replay;
using portus::Json;

void require(bool condition, const char* why) {
    if (!condition) throw std::runtime_error(why);
}

constexpr const char* first = "0a1b2c3d-0000-4000-8000-000000000001";
constexpr const char* second = "0a1b2c3d-0000-4000-8000-000000000002";

void checkMarks() {
    const auto now = portus::now_ms();
    Normalizer normalize(now, {{"http://127.0.0.1:4000", "<actio>"}});
    const auto value = Json::object({{"b", second}, {"a", Json::array({first, std::string("x/") + second + "/y", "z" + std::string(first)})},
        {"url", "http://127.0.0.1:4000/a"}, {"at", portus::iso_time(now)}, {"old", "2026-01-02T03:04:05.678Z"}, {"ms", now}, {"s", now / 1000}, {"n", 12},
        {"key", "task:" + std::to_string(now)}, {"text", "from 2026-01-02 to " + portus::iso_time(now).replace(10, 1, " ")}});
    require(normalize(value).dump() == R"({"b":"<uuid 1>","a":["<uuid 2>","x/<uuid 1>/y","z0a1b2c3d-0000-4000-8000-000000000001"],"url":"<actio>/a",)"
        R"("at":"<now>","old":"2026-01-02T03:04:05.678Z","ms":"<now>","s":"<now>","n":12,"key":"task:<now>","text":"from 2026-01-02 to <now>"})", "marks differ");
    require(normalize(Json(first)) == Json("<uuid 2>"), "a UUID lost its number");
    require(normalize(Json("2026-12-01 00:00:00.123456+00")) == Json("2026-12-01 00:00:00.123456+00"), "an old time was hidden");
    require(normalize(Json(portus::iso_time(now).substr(0, 19) + ".123456+00:00")) == Json("<now>"), "a database time was not hidden");
}

void checkMasks() {
    auto value = Json::parse(R"({"tasks":[{"f":"a","g":1},{"f":null},{}],"revision":3})");
    mask(value, "tasks.*.f");
    mask(value, "revision");
    mask(value, "missing.x");
    require(value.dump() == R"({"tasks":[{"f":"<string>","g":1},{"f":null},{}],"revision":"<number>"})", "mask differs");
}

void checkTimes() {
    // 2026-12-23T01:02:03.004Z
    constexpr std::int64_t now = 1'797'987'723'004;
    require(placeTimes("a <<now+60000 iso>> <<now-86400000 day>> <<now+0 day>> <<now-4 ms>> <<now+0 s>> b", now)
        == "a 2026-12-23T01:03:03.004Z 2026-12-22 2026-12-23 1797987723000 1797987723 b", "times differ");
    require(loose("/t/0a1b2c3d-0000-4000-8000-000000000001?at=2026-12-23T01:02:03Z&s=1797987723.0001&n=5") == "/t/<uuid>?at=<time>&s=<time>&n=5", "loose address differs");
}

void checkDigest() {
    // printf '{"a":[{"b":1,"c":"字"}],"z":null}' | sha256sum
    require(digest(Json::parse(R"({"z":null,"a":[{"c":"字","b":1}]})")).dump()
        == R"({"digest":"bd233775ce22a8c74b1ea939e4664538e8021fe8a12a45ecfb648823b3920ea4","bytes":34})", "digest differs");
}

void checkOrder() {
    using Texts = std::vector<std::string>;
    using Places = std::vector<std::size_t>;
    require(inOrderOf(Texts{"a", "b", "b", "c"}, Texts{"b", "c", "a", "b"}) == Places{2, 0, 3, 1}, "the order counts");
    require(inOrderOf(Texts{"a", "b"}, Texts{"b", "b", "a"}) == Places{2, 0, 1} && inOrderOf(Texts{"a", "b", "b"}, Texts{"b", "a"}) == Places{1, 0}, "a repeated request is lost");
    require(inOrderOf(Texts{"a", "b", "c"}, Texts{"c", "x", "a"}) == Places{2, 1, 0}, "a changed request does not stand in its place");
}

void checkDifferences() {
    require(differences(Json::parse(R"({"a":[1,2],"b":1})"), Json::parse(R"({"b":1,"a":[1,2]})")).empty(), "the order of keys counts");
    const auto found = differences(Json::parse(R"({"a":[1,2],"b":1})"), Json::parse(R"({"a":[1,3,4],"c":null})"));
    require(found.size() == 4 && found[0].starts_with("/a/1\n") && found[1].starts_with("/a/2\n") && found[2].starts_with("/b\n") && found[3].starts_with("/c\n"),
        "differences differ");
}
}

int main() try {
    checkMarks();
    checkMasks();
    checkTimes();
    checkDigest();
    checkOrder();
    checkDifferences();
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
