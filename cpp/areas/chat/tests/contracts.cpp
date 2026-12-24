// Domain: external-modules
// The contract predicates hold for the real functions and notice a wrong result.
#include "contracts/command_contract.hpp"
#include "contracts/delivery_contract.hpp"
#include "contracts/intake_contract.hpp"
#include "contracts/lease_contract.hpp"
#include "contracts/signature_contract.hpp"
#include "contracts/split_contract.hpp"
#include "discord_transport.hpp"
#include "fixture.hpp"
#include "intake_store.hpp"
#include "signature.hpp"
#include "triggers.hpp"

int main() {
    using namespace actio::chat;
    using test::require;
    return test::runTests([] {
        require(contracts::discord_signature.post(validDiscordSignature("", "x", "", "", 0), "", "x", "", "", 0)
            && !contracts::discord_signature.post(true, "", "1", "ab", "cd", 0), "signature predicate differs");
        const Lease held{"node", "2026-12-02"};
        for (const char* owner : {"node", "cpp"}) for (const char* now : {"2026-12-01", "2026-12-02", "2026-12-03"})
            require(contracts::chat_lease.post(leaseAvailable(held, owner, now), held, owner, now), "lease predicate differs");
        require(!contracts::chat_lease.post(true, held, "cpp", "2026-12-01"), "a stolen lease passed");
        for (const DeliveryFailure& failure : {DeliveryFailure{"a", true}, DeliveryFailure{"b", false}})
            require(contracts::delivery_failure.post(stateAfterFailure(failure), failure)
                && !contracts::delivery_failure.post("queued", failure), "delivery predicate differs");
        for (const char* content : {"++バックログ追加 案", "/backlog add", "会話"})
            require(contracts::backlog_command.post(backlogCommand(content), content), "command predicate differs");
        require(!contracts::backlog_command.post(std::optional<std::string>("会話"), "会話"), "an ordinary message passed");
        for (const char* text : {R"({"purpose":"","change":"","acceptance":[],"questions":[]})", R"({"purpose":"p","change":"c","acceptance":["a"],"questions":[]})"}) {
            const auto review = portus::Json::parse(text);
            require(contracts::intake_information.post(requireIntakeInformation(review), review), "intake predicate differs");
        }
        const auto empty = portus::Json::parse(R"({"purpose":"","change":"","acceptance":[],"questions":[]})");
        require(!contracts::intake_information.post(empty, empty), "a silent gap passed");
        for (const std::string& text : {std::string(), std::string(5000, 'a') + "\n😀" + std::string(3000, 'b')})
            require(contracts::chat_pieces.post(splitChatText(text), text, 1750), "split predicate differs");
        require(!contracts::chat_pieces.post({"a"}, "ab", 1750), "lost text passed");
    });
}
