#ifndef TASK_STACKS_H
#define TASK_STACKS_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/**
 * Minimum free stack of the firmware tasks (US-152), for /api/system-status and the
 * [DIAG] log line.
 *
 * The firmware takes a snapshot of every task with uxTaskGetSystemState(), which walks the
 * task lists with the scheduler suspended, and this file picks the watched tasks out of it.
 * No task handles: log_out (US-151) deletes itself when syslog is turned off, and a handle
 * taken a moment earlier could point to a freed task. A task deleted but not yet freed by
 * the IDLE task (state eDeleted) counts as absent.
 *
 * Pure logic, no FreeRTOS, no heap: covered by the native tests (test_task_stacks).
 */

#define TASK_STACKS_COUNT 6

// Order of the spec. "USB HID Host" is the task of lib/usb_host_hid/hid_host.c; "mqtt_task"
// is the task of esp-mqtt, present only while an MQTT use is on (US-168)
static const char* const TASK_STACKS_WATCHED[TASK_STACKS_COUNT] = {
    "loopTask", "ups_poll", "USB HID Host", "usb_host_events", "log_out", "mqtt_task",
};

// One task of the snapshot
struct TaskStackSample {
    const char* name;
    uint32_t free_bytes; // high water mark: minimum free stack since the task started
    bool deleted;        // eDeleted: waiting for the IDLE task to free it
};

// One watched task. name points to TASK_STACKS_WATCHED, never into the snapshot
struct TaskStackReading {
    const char* name;
    bool present;
    uint32_t free_bytes;
};

// Fills out[] in the order of TASK_STACKS_WATCHED and returns how many tasks are present
static inline size_t task_stacks_select(const TaskStackSample* snap, size_t n,
                                        TaskStackReading out[TASK_STACKS_COUNT]) {
    size_t present = 0;
    for (size_t i = 0; i < TASK_STACKS_COUNT; i++) {
        out[i].name = TASK_STACKS_WATCHED[i];
        out[i].present = false;
        out[i].free_bytes = 0;
        for (size_t j = 0; snap && j < n; j++) {
            if (snap[j].deleted || !snap[j].name) continue;
            if (strcmp(snap[j].name, TASK_STACKS_WATCHED[i]) == 0) {
                out[i].present = true;
                out[i].free_bytes = snap[j].free_bytes;
                present++;
                break;
            }
        }
    }
    return present;
}

// "loopTask 9876, ups_poll 2100" with the present tasks only, "none" without any.
// Always terminated when len > 0, cut without overflow; returns the characters written
static inline size_t task_stacks_format(const TaskStackReading* r, size_t n, char* buf, size_t len) {
    if (!buf || len == 0) return 0;
    buf[0] = '\0';
    size_t used = 0;
    bool any = false;
    for (size_t i = 0; r && i < n && used < len - 1; i++) {
        if (!r[i].present) continue;
        int w = snprintf(buf + used, len - used, "%s%s %lu", any ? ", " : "", r[i].name,
                         (unsigned long)r[i].free_bytes);
        any = true;
        if (w < 0 || (size_t)w >= len - used) {
            // Cut. Terminated by hand: a non-C99 snprintf (MinGW) leaves it open and returns -1
            used = len - 1;
            buf[used] = '\0';
            break;
        }
        used += (size_t)w;
    }
    if (!any) {
        snprintf(buf, len, "none");
        used = strlen(buf);
    }
    return used;
}

#endif // TASK_STACKS_H
