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

// One "[DIAG] Stack free (<when>): loopTask 9876, ..." line through AppLogger
void log(const char* when);

} // namespace TaskStackProbe

#endif // TASK_STACK_PROBE_H
