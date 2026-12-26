// Domain: administration
// What is sent to Cernere at the start, and when nothing is.
#include <algorithm>
#include <cstdio>
#include "actio/access/cernere.hpp"
#include "harness.hpp"
#include "schema_sync.hpp"

namespace {
using namespace platform_test;

struct Cernere final : actio::access::CernereGateway {
    std::vector<Json> sent;
    std::optional<std::string> refusal;
    std::vector<Answer> request(std::string_view module, std::string_view action, std::vector<Json> payloads) override {
        require(module == "managed_project" && action == "update_schema" && payloads.size() == 1, "another command was sent");
        sent.push_back(payloads.front());
        return {{Json::object({{"message", "ok"}, {"key", "actio"}, {"columnsAdded", Json::array({"example:greeting_style"})}}), refusal}};
    }
};

std::shared_ptr<Cernere> start(bool localMode, Settings settings, std::optional<std::string> refusal = {}) {
    const auto cernere = std::make_shared<Cernere>();
    cernere->refusal = std::move(refusal);
    const auto target = services(localMode, std::move(settings));
    target->users = actio::access::makeCernereUsers(cernere);
    actio::platform::syncProjectSchema(*target);
    return cernere;
}
}

int main() try {
    const Settings complete{{"CERNERE_URL", "https://cernere.example.test"}, {"CERNERE_PROJECT_CLIENT_ID", "actio"},
                            {"CERNERE_PROJECT_CLIENT_SECRET", "fixture-only"}};
    require(start(true, complete)->sent.empty(), "local mode asked Cernere");
    for (const auto& [missing, value] : complete) {
        auto settings = complete;
        settings.erase(missing);
        require(start(false, settings)->sent.empty(), "asked Cernere without its settings");
    }
    const auto sent = start(false, complete)->sent;
    require(sent.size() == 1 && sent.front() == Json::parse(R"json({"project":{"key":"actio","name":"Actio"},"user_data":{"columns":{
        "example:greeting_style":{"type":"text","module":"example","description":"挨拶スタイル (formal/casual)"}}}})json"),
        "the definition differs from Node's");
    require(start(false, complete, "refused")->sent.size() == 1, "a refusal was not the end of it");

    // The server runs it once after it assembled everything.
    const auto app = actio::assembleApp("test", services(true, {{"ACTIO_LOCAL_MODE", "1"}}));
    require(std::ranges::count(app.starts, "cernere-schema", &actio::Job::name) == 1, "the start does not run it");
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
