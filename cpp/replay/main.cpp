// Domain: service-runtime
// actio_golden [--update] <backend> <sql folder> <records folder>... [-- suite...]
// Replays what the Node version answered (cpp/golden) against the C++ backend. ACTIO_GOLDEN_DATABASE_URL names a
// throwaway PostgreSQL on this computer; every record gets a database of its own there, which is dropped again. Without
// the variable nothing is checked and the exit code is 77. scripts/cpp-cloud.sh golden starts that PostgreSQL and sets
// the clocks (clock.cpp).
// --update writes what came instead into the records. Read the difference before committing it.
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <thread>
#include "../admin/schema.hpp"
#include "normalize.hpp"
#include "actio/numeric.hpp"
#include "portus/env.hpp"
#include "portus/postgres.hpp"
#include "portus/url.hpp"
#include "portus/util.hpp"
#include "suite.hpp"

namespace {
using namespace std::chrono_literals;
namespace fs = std::filesystem;
constexpr int skipped = 77;
// The records are true on their day only. scripts/cpp-cloud.sh golden sets every clock to the start of these hours.
constexpr std::int64_t recordedFrom = 1'798'030'800'000, recordedUntil = recordedFrom + 60 * 60 * 1000;  // 2026-12-23T13:00Z

std::string read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot read " + path.string());
    return {std::istreambuf_iterator<char>(file), {}};
}

portus::PostgresPolicy policy() {
    return {.capacity = 2, .acquire_timeout = 30s, .statement_timeout = 60s, .keepalive_idle = 30s, .idle_timeout = 30s, .connect_timeout = 10s,
            .application_name = "actio_golden"};
}

portus::DbDeadline soon() { return std::chrono::steady_clock::now() + 60s; }

void run(portus::DbConnection& db, const std::string& script) {
    for (const auto& statement : actio::admin::splitStatements(script)) {
        try {
            db.query({statement, {}, portus::db_max_rows}, soon());
        } catch (const portus::DbRejected& refused) {
            throw std::runtime_error("PostgreSQL refused (" + std::string(refused.sqlstate()) + "): " + statement.substr(0, 200));
        }
    }
}

struct Server {
    std::string url;

    // The same server with another database.
    std::string database(const std::string& name) const { return url.substr(0, url.rfind('/') + 1) + name; }
};

Server readServer(const std::string& value) {
    const std::string text = value;
    const auto scheme = text.find("://");
    portus::Url url;
    // Only this computer, so that no slip of a setting reaches a real database. A query could name another host.
    if (scheme == std::string::npos || text.contains('?') || !portus::parse_url("http" + text.substr(scheme), url) || (url.host != "127.0.0.1" && url.host != "localhost" && url.host != "::1"))
        throw std::invalid_argument("ACTIO_GOLDEN_DATABASE_URL must name a PostgreSQL on this computer");
    return {text};
}

actio::replay::Outcome check(const fs::path& file, const fs::path& program, const fs::path& sql, const std::string& base, const Server& server,
                             const fs::path& scratch, bool update) {
    const auto now = portus::now_ms();
    const auto written = read(file);
    const auto record = portus::Json::parse(actio::replay::placeTimes(written, now));
    const auto name = "actio_golden_" + file.stem().string() + '_' + std::to_string(now % 1'000'000);
    portus::PostgresPool main(server.url, policy());
    run(*main.acquire(soon()), "CREATE DATABASE " + name);
    actio::replay::Outcome outcome;
    try {
        portus::PostgresPool pool(server.database(name), policy());
        const auto db = pool.acquire(soon());
        run(*db, read(sql / "schema.sql"));
        run(*db, actio::replay::placeTimes(base, now));
        run(*db, record.at("seed").as_string());
        const auto folder = scratch / file.stem();
        fs::create_directories(folder);
        outcome = actio::replay::play(record, {program, folder, server.database(name), *db});
        if (update && !outcome.found.empty()) std::ofstream(file, std::ios::binary) << actio::replay::rewrite(portus::Json::parse(written), outcome);
    } catch (const std::exception& error) {
        outcome.wrong.push_back(error.what());
    }
    run(*main.acquire(soon()), "DROP DATABASE " + name + " WITH (FORCE)");
    return outcome;
}
}

int main(int count, char** arguments) try {
    std::vector<std::string> given(arguments + 1, arguments + count);
    const bool update = !given.empty() && given.front() == "--update";
    if (update) given.erase(given.begin());
    const auto split = std::ranges::find(given, "--");
    if (split - given.begin() < 3) {
        std::fprintf(stderr, "usage: actio_golden [--update] <backend> <sql folder> <records folder>... [-- suite...]\n");
        return 2;
    }
    const auto address = portus::get_env("ACTIO_GOLDEN_DATABASE_URL");
    if (address.empty()) {
        std::printf("ACTIO_GOLDEN_DATABASE_URL is not set: nothing was checked\n");
        return skipped;
    }
    const auto server = readServer(address);
    {
        portus::PostgresPool main(server.url, policy());
        const auto there = actio::requireNumber<std::int64_t>(main.acquire(soon())->query({"SELECT (extract(epoch FROM now()) * 1000)::bigint::text", {}, 1}, soon()).at(0).at(0).value());
        for (const std::int64_t now : {portus::now_ms(), std::int64_t{there}})
            if (now < recordedFrom || now >= recordedUntil)
                throw std::runtime_error("the clocks are not at the day of the records; run scripts/cpp-cloud.sh golden");
    }
    const std::vector<std::string> wanted(split == given.end() ? split : split + 1, given.end());
    std::vector<fs::path> files;
    for (auto folder = given.begin() + 2; folder != split; ++folder)
        for (const auto& entry : fs::directory_iterator(*folder))
            if (entry.path().extension() == ".json" && (wanted.empty() || std::ranges::contains(wanted, entry.path().stem().string()))) files.push_back(entry.path());
    std::ranges::sort(files);
    if (files.empty()) throw std::runtime_error("no such record");
    const auto base = read(fs::path(given[2]) / "base.sql");
    const auto scratch = fs::temp_directory_path() / ("actio-golden-" + std::to_string(portus::now_ms()));
    fs::create_directories(scratch);

    std::atomic<std::size_t> next = 0, failed = 0;
    std::mutex printing;
    const auto work = [&] {
        for (auto at = next++; at < files.size(); at = next++) {
            const auto outcome = check(files[at], fs::absolute(given[0]), given[1], base, server, scratch, update);
            const std::lock_guard lock(printing);
            std::printf("%s %s: %d 要求, 差 %zu\n", outcome.wrong.empty() ? "ok  " : "FAIL", files[at].stem().string().c_str(), outcome.requests, outcome.wrong.size());
            for (const auto& one : outcome.wrong) std::printf("  %s\n", one.c_str());
            std::fflush(stdout);
            failed += !outcome.wrong.empty();
        }
    };
    {
        // Most of a record is waiting, so several run at once.
        std::vector<std::jthread> workers;
        for (int i = 0; i < 4; ++i) workers.emplace_back(work);
    }
    if (failed) std::printf("logs: %s\n", scratch.string().c_str());
    else fs::remove_all(scratch);
    return failed ? 1 : 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 2;
}
