#ifndef IDLE_H
#define IDLE_H

// Waits while nobody has used EkoSim for SIMULATION_IDLE_SECONDS. The API records use in
// simulation_activity. Without the setting, the table or the database, it returns at once.
void waitWhileIdle();

#endif
