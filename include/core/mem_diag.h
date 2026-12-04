#ifndef MEM_DIAG_H
#define MEM_DIAG_H

#include <stdint.h>
#include "core/mem_diag_data.h"

/**
 * Heap figures and failed allocations (US-156).
 *
 * - Registers the ESP-IDF failed allocation hook: every failed heap_caps_malloc() is
 *   counted, with size, caps, task and uptime of the last one, in RTC memory
 *   (core/alloc_fail_record.h). The hook neither logs nor allocates.
 * - loop() writes at most one "WARN [MEM] Allocation failed" line every 60 s, with the
 *   number of failures that were not written.
 * - After a software restart or a crash, the failures of the previous boot are logged once
 *   at boot and kept in the diagnostics and in the USB export.
 */
namespace MemDiag {
    // In setup(), right after CrashDiag::begin()
    void begin();
    // Right after CrashDiag::logBootInfo(): the failures of the previous boot, if any
    void logBootInfo();
    // From loop()
    void loop(uint32_t now_ms);
    // Heap figures and failed allocations, for /api/system-status and the USB export
    void snapshot(MemDiagData& out);
}

#endif // MEM_DIAG_H
