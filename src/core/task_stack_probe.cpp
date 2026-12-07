#include "core/task_stack_probe.h"
#include "core/app_logger.h"
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace TaskStackProbe {

bool read(TaskStackReading out[TASK_STACKS_COUNT]) {
    // On the heap and only for the time of the read: no fixed memory for a diagnostic.
    // A few spare entries for tasks created between the count and the snapshot
    UBaseType_t cap = uxTaskGetNumberOfTasks() + 4;
    TaskStatus_t* st = static_cast<TaskStatus_t*>(malloc(cap * sizeof(TaskStatus_t)));
    TaskStackSample* snap = static_cast<TaskStackSample*>(malloc(cap * sizeof(TaskStackSample)));
    bool ok = false;
    if (st && snap) {
        // Walks the task lists with the scheduler suspended: safe also for log_out, which
        // deletes itself. 0 when the array is too small
        UBaseType_t n = uxTaskGetSystemState(st, cap, nullptr);
        if (n > 0) {
            for (UBaseType_t i = 0; i < n; i++) {
                snap[i].name = st[i].pcTaskName;
                // StackType_t is uint8_t in ESP-IDF: the high water mark is in bytes
                snap[i].free_bytes = (uint32_t)st[i].usStackHighWaterMark;
                snap[i].deleted = st[i].eCurrentState == eDeleted;
            }
            // The readings name TASK_STACKS_WATCHED, not the snapshot freed below
            task_stacks_select(snap, n, out);
            ok = true;
        }
    }
    free(snap);
    free(st);
    return ok;
}

void logReadings(const char* when, const TaskStackReading r[TASK_STACKS_COUNT]) {
    char line[160];
    task_stacks_format(r, TASK_STACKS_COUNT, line, sizeof(line));
    AppLogger::log("INFO", "[DIAG] Stack free (%s): %s", when, line);
}

void logSnapshotFailed(const char* when) {
    AppLogger::log("WARN", "[DIAG] Stack free (%s): task snapshot failed", when);
}

void log(const char* when) {
    TaskStackReading r[TASK_STACKS_COUNT];
    if (!read(r)) {
        logSnapshotFailed(when);
        return;
    }
    logReadings(when, r);
}

} // namespace TaskStackProbe
