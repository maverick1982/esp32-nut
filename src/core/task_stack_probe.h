#ifndef TASK_STACK_PROBE_H
#define TASK_STACK_PROBE_H

#include "core/task_stacks.h"

/**
 * Minimum free stack of the watched tasks (US-152), read from a FreeRTOS snapshot
 * (uxTaskGetSystemState). Picking and formatting are in core/task_stacks.h.
 */
namespace TaskStackProbe {

// false when the snapshot fails (no memory for it): the caller leaves the data out
bool read(TaskStackReading out[TASK_STACKS_COUNT]);

// The INFO line "[DIAG] Stack free (<when>): loopTask 9876, ..." of readings already taken
void logReadings(const char* when, const TaskStackReading r[TASK_STACKS_COUNT]);

// The WARN line "[DIAG] Stack free (<when>): task snapshot failed"
void logSnapshotFailed(const char* when);

// read() and one of the two lines above through AppLogger
void log(const char* when);

} // namespace TaskStackProbe

#endif // TASK_STACK_PROBE_H
