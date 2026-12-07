#ifndef CORE_DIAG_LOG_POLICY_H
#define CORE_DIAG_LOG_POLICY_H

#include <stddef.h>
#include <stdint.h>

#include "core/task_stacks.h"

/**
 * When the periodic [DIAG] Stack free and [DIAG] Heap lines are written (US-165).
 *
 * The values are minimums since the boot (high water marks, minimum free heap): they can
 * only go down, so a new line means new memory use. A line is due at the first check,
 * on a drop of at least the step from the last written line, and otherwise once an hour.
 *
 * Pure logic, no FreeRTOS: covered by the native tests (test_diag_log_policy). The times
 * are millis(): unsigned differences, correct across the wrap.
 */

static const uint32_t DIAG_LOG_REMINDER_MS = 60UL * 60UL * 1000UL;
static const uint32_t STACK_LOG_STEP = 256;   // bytes of minimum free stack of one task
static const uint32_t HEAP_LOG_STEP = 4096;   // bytes of minimum free heap

// Stack line: due also when a watched task appears or goes away (log_out follows syslog)
class StackLogPolicy {
public:
    bool due(const TaskStackReading r[TASK_STACKS_COUNT], uint32_t now) const {
        if (!_written) return true;
        for (size_t i = 0; i < TASK_STACKS_COUNT; i++) {
            if (r[i].present != _last[i].present) return true;
            if (r[i].present && _last[i].free_bytes >= r[i].free_bytes + STACK_LOG_STEP) return true;
        }
        return (uint32_t)(now - _lastMs) >= DIAG_LOG_REMINDER_MS;
    }

    void written(const TaskStackReading r[TASK_STACKS_COUNT], uint32_t now) {
        for (size_t i = 0; i < TASK_STACKS_COUNT; i++) _last[i] = r[i];
        _lastMs = now;
        _written = true;
    }

private:
    TaskStackReading _last[TASK_STACKS_COUNT] = {};
    uint32_t _lastMs = 0;
    bool _written = false;
};

// Heap line: only the minimum free heap decides; free heap and largest block are shown
class HeapLogPolicy {
public:
    bool due(uint32_t min_free, uint32_t now) const {
        if (!_written) return true;
        if (_lastMinFree >= min_free + HEAP_LOG_STEP) return true;
        return (uint32_t)(now - _lastMs) >= DIAG_LOG_REMINDER_MS;
    }

    void written(uint32_t min_free, uint32_t now) {
        _lastMinFree = min_free;
        _lastMs = now;
        _written = true;
    }

private:
    uint32_t _lastMinFree = 0;
    uint32_t _lastMs = 0;
    bool _written = false;
};

// A warning repeated by a periodic check: the first time, then at most once an hour
class HourlyThrottle {
public:
    bool take(uint32_t now) {
        if (_taken && (uint32_t)(now - _lastMs) < DIAG_LOG_REMINDER_MS) return false;
        _taken = true;
        _lastMs = now;
        return true;
    }

private:
    uint32_t _lastMs = 0;
    bool _taken = false;
};

#endif // CORE_DIAG_LOG_POLICY_H
