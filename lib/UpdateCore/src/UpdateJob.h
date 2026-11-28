#ifndef UPDATE_JOB_H
#define UPDATE_JOB_H

#include <stddef.h>
#include <stdint.h>

// The work of the online update task, which exists only while it does one (US-150)
enum class UpdateJob : uint8_t { None, Install, ManualCheck, AutoCheck };

// Memory needed before opening a TLS session to GitHub, for a check or an install
constexpr size_t UPDATE_MIN_FREE_HEAP = 95 * 1024;
constexpr size_t UPDATE_MIN_FREE_BLOCK = 36 * 1024;

inline bool updateMemoryOk(size_t free_heap, size_t largest_block) {
    return free_heap >= UPDATE_MIN_FREE_HEAP && largest_block >= UPDATE_MIN_FREE_BLOCK;
}

// Nothing while a task is running or the board is restarting; otherwise the install
// first, then a manual check, then the automatic one
inline UpdateJob nextUpdateJob(bool task_running, bool restarting, bool want_install, bool want_check,
                               bool auto_due) {
    if (task_running || restarting) return UpdateJob::None;
    if (want_install) return UpdateJob::Install;
    if (want_check) return UpdateJob::ManualCheck;
    if (auto_due) return UpdateJob::AutoCheck;
    return UpdateJob::None;
}

#endif // UPDATE_JOB_H
