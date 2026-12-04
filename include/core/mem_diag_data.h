#ifndef MEM_DIAG_DATA_H
#define MEM_DIAG_DATA_H

#include <stdint.h>
#include "core/alloc_fail_record.h"

// Heap figures and failed allocations (US-156), copied by MemDiag::snapshot() and written
// by WebApiJson::memDiagJson() (/api/system-status, "diagnostics") and by UsbDiagJson (the
// "memory" object of the export): one source, so the two files cannot drift apart.
struct MemDiagData {
    uint32_t heap_free = 0;
    uint32_t heap_min_free = 0;
    uint32_t heap_largest_block = 0;
    uint32_t heap_total = 0;     // 8-bit capable heap
    AllocFailRecord current{};   // failures since this boot
    bool has_previous = false;   // failures of the boot before a software restart or a crash
    AllocFailRecord previous{};
};

#endif // MEM_DIAG_DATA_H
