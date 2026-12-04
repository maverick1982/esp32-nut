#ifndef ALLOC_FAIL_RECORD_H
#define ALLOC_FAIL_RECORD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * Failed heap allocations (US-156).
 *
 * The heap minimum only says how close the board came to running out of memory; this
 * record says whether it did. ESP-IDF calls the failed allocation hook registered by
 * MemDiag on every failed heap_caps_malloc(), and the hook feeds this record.
 *
 * - alloc_fail_note() runs inside that hook, right when memory is missing, possibly on
 *   both cores at once (the caller holds a spinlock): no heap, no log, no library calls,
 *   fixed size (a longer task name is cut).
 * - The record lives in RTC memory, so it survives a software restart or a crash: a
 *   failed allocation that made the firmware abort is still visible after the reboot.
 *   alloc_fail_boot() hands it over once as "previous boot" and arms a fresh record. After
 *   a power cycle the RTC memory holds garbage: the copy stays inside the buffers.
 * - MemWarnLimiter keeps the System Log to one "Allocation failed" line every 60 s, with
 *   the number of failures that were not written.
 *
 * Pure logic, no FreeRTOS, no Arduino: covered by the native tests (test_mem_diag).
 */

#define ALLOC_FAIL_TASK_LEN 16 // configMAX_TASK_NAME_LEN, terminator included
#define ALLOC_FAIL_MAGIC 0x4E55414Du // "NUAM"
#define MEM_WARN_INTERVAL_MS 60000u

struct AllocFailRecord {
    uint32_t magic;
    uint32_t count;    // failures since the boot
    uint32_t size;     // bytes asked by the last one
    uint32_t caps;     // MALLOC_CAP_* asked by the last one
    uint32_t uptime_s; // uptime of the last one
    char task[ALLOC_FAIL_TASK_LEN]; // task of the last one
};

// Called by the failed allocation hook
static inline void alloc_fail_note(AllocFailRecord* r, uint32_t size, uint32_t caps, const char* task,
                                   uint32_t uptime_s) {
    if (!r) return;
    if (r->count < UINT32_MAX) r->count++;
    r->size = size;
    r->caps = caps;
    r->uptime_s = uptime_s;
    const char* s = task ? task : "?";
    size_t n = 0;
    while (n < ALLOC_FAIL_TASK_LEN - 1 && s[n] != '\0') {
        r->task[n] = s[n];
        n++;
    }
    r->task[n] = '\0';
}

// At boot. keep: the reset was neither a power on nor a brownout, so the RTC record may be
// valid. has_prev tells whether prev_out holds the failures of the previous boot. The
// record is always armed again, empty.
static inline void alloc_fail_boot(AllocFailRecord* rec, bool keep, AllocFailRecord* prev_out, bool* has_prev) {
    bool ok = rec && keep && rec->magic == ALLOC_FAIL_MAGIC && rec->count > 0;
    if (ok && prev_out) {
        prev_out->magic = rec->magic;
        prev_out->count = rec->count;
        prev_out->size = rec->size;
        prev_out->caps = rec->caps;
        prev_out->uptime_s = rec->uptime_s;
        for (size_t i = 0; i < ALLOC_FAIL_TASK_LEN; i++) prev_out->task[i] = rec->task[i];
        prev_out->task[ALLOC_FAIL_TASK_LEN - 1] = '\0';
    }
    if (has_prev) *has_prev = ok && prev_out;
    if (!rec) return;
    rec->count = 0;
    rec->size = 0;
    rec->caps = 0;
    rec->uptime_s = 0;
    for (size_t i = 0; i < ALLOC_FAIL_TASK_LEN; i++) rec->task[i] = '\0';
    rec->magic = ALLOC_FAIL_MAGIC;
}

struct MemWarnLimiter {
    uint32_t logged_count; // count at the last line written
    uint32_t last_ms;      // millis() of the last line written
    bool any;              // a line was written since the boot
};

// True when a line is due: there are new failures and the last line is at least 60 s old
// (unsigned arithmetic: millis() wrapping after 49.7 days is fine). not_logged gets the
// failures between the last line and this one that were not written.
static inline bool mem_warn_due(MemWarnLimiter* l, uint32_t count, uint32_t now_ms, uint32_t* not_logged) {
    if (!l || count <= l->logged_count) return false;
    if (l->any && (uint32_t)(now_ms - l->last_ms) < MEM_WARN_INTERVAL_MS) return false;
    if (not_logged) *not_logged = count - l->logged_count - 1;
    l->logged_count = count;
    l->last_ms = now_ms;
    l->any = true;
    return true;
}

#endif // ALLOC_FAIL_RECORD_H
