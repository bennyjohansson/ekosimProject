#include "PostgreSQLManager.h"
#include "idle.h"

#include <cassert>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>

using Clock = std::chrono::steady_clock;

static double waited()
{
    const auto start = Clock::now();
    waitWhileIdle();
    return std::chrono::duration<double>(Clock::now() - start).count();
}

// Run only against an empty, disposable test database.
int main()
{
    PostgreSQLManager admin;
    assert(admin.connect());
    const auto value = [&](const std::string& query) {
        std::unique_ptr<PGresult, decltype(&PQclear)> result(admin.executeQuery(query), &PQclear);
        assert(result && PQntuples(result.get()) == 1);
        return std::string(PQgetvalue(result.get(), 0, 0));
    };

    unsetenv("SIMULATION_IDLE_SECONDS");
    assert(waited() < 1);
    setenv("SIMULATION_IDLE_SECONDS", "60", 1);
    assert(waited() < 1); // No table yet: keep running.

    assert(admin.executeCommand(
        "CREATE TABLE simulation_activity (id boolean PRIMARY KEY DEFAULT true CHECK (id), "
        "last_used timestamptz NOT NULL DEFAULT now(), paused_at timestamptz, checked_at timestamptz)"));
    assert(waited() < 1); // No row yet: keep running.
    assert(admin.executeCommand("INSERT INTO simulation_activity DEFAULT VALUES"));
    assert(waited() < 1); // Just used.
    assert(value("SELECT checked_at IS NULL FROM simulation_activity") == "t");

    assert(admin.executeCommand("UPDATE simulation_activity SET last_used = now() - interval '61 seconds'"));
    std::thread visitor([] {
        std::this_thread::sleep_for(std::chrono::seconds(5));
        PostgreSQLManager api;
        assert(api.connect());
        assert(api.executeCommand("UPDATE simulation_activity SET last_used = now() WHERE paused_at IS NOT NULL"));
    });
    const double pause = waited();
    visitor.join();
    assert(pause > 4 && pause < 12);
    assert(value("SELECT paused_at IS NULL AND checked_at > now() - interval '5 seconds' FROM simulation_activity") == "t");
    assert(admin.executeCommand("DROP TABLE simulation_activity"));
}
