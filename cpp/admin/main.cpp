// Domain: administration
// The maintenance commands that ran on Node: `config:seal` and `db:*`. Nothing here prints a setting's value.
#include <cstdio>
#include <exception>
#include <iostream>
#include <iterator>
#include <string_view>
#include "actio/platform/settings.hpp"
#include "portus/env.hpp"
#include "portus/postgres.hpp"
#include "schema.hpp"

namespace {
int usage() {
    std::fputs("actio_admin seal                 標準入力の JSON を、暗号化した設定として書く\n"
               "actio_admin db-check <sql の場所>  DB に足りないものを出す。何も変えない\n"
               "actio_admin db-apply <sql の場所>  表を最新にする。空の DB には全体を作る\n", stderr);
    return 2;
}

int seal() {
    try {
        std::string input{std::istreambuf_iterator<char>(std::cin), {}};
        actio::platform::saveLocalConfig(input, [](const std::string& key) { return portus::get_env(key.c_str()); });
    } catch (const std::exception&) {
        // The cause could quote the input, so it stays unsaid, as in Node.
        std::fputs("Config save failed. Check allowed settings, destination and ACTIO_CONFIG_KEY.\n", stderr);
        return 1;
    }
    std::puts("Encrypted local config saved; restart through Excubitor when authorized.");
    return 0;
}

int database(bool apply, const std::filesystem::path& sql) {
    using namespace std::chrono_literals;
    const auto services = actio::makeServices(false, {});
    actio::platform::installSettings(*services);
    // One session, and room for a statement that rewrites a large table.
    portus::PostgresPool pool(services->setting("DATABASE_URL"), {1, 15s, 10min, 15s, 30s, 10s, "actio_admin"});
    const auto deadline = std::chrono::steady_clock::now() + 30min;
    const auto db = pool.acquire(deadline);
    const auto outcome = actio::admin::prepareDatabase(*db, sql, apply, deadline);
    for (const auto& problem : outcome.problems) std::printf("足りない: %s\n", problem.c_str());
    if (!outcome.problems.empty()) {
        std::puts("DB は変えていません。");
        return 1;
    }
    if (outcome.recorded) std::puts(apply ? "いまの DB を、この版の始まりとして記録しました。" : "表はそろっています。まだ記録していません。");
    for (const auto& name : outcome.applied) std::printf("%s: %s\n", apply ? "流しました" : "まだ流していない", name.c_str());
    if (outcome.applied.empty()) std::puts("DB は最新です。");
    return 0;
}
}

int main(int argc, char** argv) try {
    const std::string_view command = argc > 1 ? argv[1] : "";
    if (command == "seal" && argc == 2) return seal();
    if ((command == "db-apply" || command == "db-check") && argc == 3) return database(command == "db-apply", argv[2]);
    return usage();
} catch (const std::exception& error) {
    std::fprintf(stderr, "actio_admin: %s\n", error.what());
    return 1;
}
