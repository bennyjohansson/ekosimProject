#include "idle.h"
#include "PostgreSQLManager.h"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

namespace
{
// Changes the row only when idle or just resumed, so a world in use causes no writes.
// checked_at shows /health/simulation that a paused engine is still alive.
const char* const CHECK =
    "UPDATE simulation_activity SET checked_at = now(), "
    "paused_at = CASE WHEN last_used < now() - $1::int * interval '1 second' THEN COALESCE(paused_at, now()) END "
    "WHERE paused_at IS NOT NULL OR last_used < now() - $1::int * interval '1 second' "
    "RETURNING paused_at IS NOT NULL";

enum class Answer { run, pause, unknown };

Answer check(PostgreSQLManager& database, const char* idle_seconds)
{
    if (!database.connect())
        return Answer::unknown;
    std::unique_ptr<PGresult, decltype(&PQclear)> result(database.executeParams(CHECK, 1, &idle_seconds), &PQclear);
    if (!result)
        return Answer::unknown;
    return PQntuples(result.get()) == 1 && *PQgetvalue(result.get(), 0, 0) == 't' ? Answer::pause : Answer::run;
}
} // namespace

void waitWhileIdle()
{
    const char* setting = std::getenv("SIMULATION_IDLE_SECONDS");
    const int seconds = setting ? std::atoi(setting) : 0;
    if (seconds <= 0)
        return;

    static PostgreSQLManager database;
    const std::string idle_seconds = std::to_string(seconds);
    if (check(database, idle_seconds.c_str()) != Answer::pause)
        return;

    std::cout << "Simulation paused: nobody is using EkoSim" << std::endl;
    // A database restart must not end the pause, so only a clear answer does.
    do
        std::this_thread::sleep_for(std::chrono::seconds(3));
    while (check(database, idle_seconds.c_str()) != Answer::run);
    std::cout << "Simulation continues" << std::endl;
}
