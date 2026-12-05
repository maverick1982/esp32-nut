#include "core/mem_diag.h"
#include "core/app_logger.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Survives esp_restart() and a crash, not a power cycle: alloc_fail_boot() checks the magic
static RTC_NOINIT_ATTR AllocFailRecord s_alloc;
static AllocFailRecord s_prev;
static bool s_has_prev = false;
static MemWarnLimiter s_limiter = {};
// Two cores can fail an allocation at the same time; the hook may also run from an ISR
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

// Called by ESP-IDF on every failed allocation, right when memory is missing: no log, no
// heap, only a short critical section. pcTaskGetName() returns the name kept in the TCB
static void IRAM_ATTR onAllocFailed(size_t size, uint32_t caps, const char* function_name) {
    (void)function_name; // always heap_caps_malloc/realloc/calloc: tells nothing more
    const uint32_t uptime_s = (uint32_t)(esp_timer_get_time() / 1000000LL);
    portENTER_CRITICAL_SAFE(&s_lock);
    alloc_fail_note(&s_alloc, (uint32_t)size, caps, pcTaskGetName(NULL), uptime_s);
    portEXIT_CRITICAL_SAFE(&s_lock);
}

static void copyCurrent(AllocFailRecord& out) {
    portENTER_CRITICAL(&s_lock);
    out = s_alloc;
    portEXIT_CRITICAL(&s_lock);
}

namespace MemDiag {

void begin() {
    // Same rule as the controlled restart counter of CrashDiag: after a power on or a
    // brownout the RTC memory holds garbage
    const esp_reset_reason_t r = esp_reset_reason();
    const bool keep = r != ESP_RST_POWERON && r != ESP_RST_BROWNOUT;
    portENTER_CRITICAL(&s_lock);
    alloc_fail_boot(&s_alloc, keep, &s_prev, &s_has_prev);
    portEXIT_CRITICAL(&s_lock);
    heap_caps_register_failed_alloc_callback(onAllocFailed);
}

void logBootInfo() {
    if (!s_has_prev) return;
    AppLogger::log("WARN", "[MEM] Before the restart: %lu allocations failed, last %lu B, caps 0x%08lX, task '%s', uptime %lu s",
                   (unsigned long)s_prev.count, (unsigned long)s_prev.size, (unsigned long)s_prev.caps,
                   s_prev.task, (unsigned long)s_prev.uptime_s);
}

void loop(uint32_t now_ms) {
#ifdef MEM_DIAG_FAIL_TEST
    // Test build (US-156): six impossible allocations, one every 10 s from 60 s of uptime.
    // Turned on with PLATFORMIO_BUILD_FLAGS=-DMEM_DIAG_FAIL_TEST, never in a release
    static uint8_t s_test_done = 0;
    static uint32_t s_test_last = 0;
    if (s_test_done < 6 && now_ms >= 60000 && (s_test_done == 0 || now_ms - s_test_last >= 10000)) {
        s_test_last = now_ms;
        s_test_done++;
        void* p = heap_caps_malloc(8 * 1024 * 1024, MALLOC_CAP_8BIT);
        free(p);
    }
#endif

    AllocFailRecord cur;
    copyCurrent(cur);
    uint32_t not_logged = 0;
    if (!mem_warn_due(&s_limiter, cur.count, now_ms, &not_logged)) return;
    cur.task[ALLOC_FAIL_TASK_LEN - 1] = '\0';
    if (not_logged > 0) {
        AppLogger::log("WARN", "[MEM] Allocation failed: %lu B, caps 0x%08lX, task '%s', uptime %lu s (%lu not logged)",
                       (unsigned long)cur.size, (unsigned long)cur.caps, cur.task,
                       (unsigned long)cur.uptime_s, (unsigned long)not_logged);
    } else {
        AppLogger::log("WARN", "[MEM] Allocation failed: %lu B, caps 0x%08lX, task '%s', uptime %lu s",
                       (unsigned long)cur.size, (unsigned long)cur.caps, cur.task,
                       (unsigned long)cur.uptime_s);
    }
}

void snapshot(MemDiagData& out) {
    // heap_free and heap_min_free keep the capabilities of the earlier diagnostics
    // (MALLOC_CAP_DEFAULT), so the numbers stay comparable with the earlier field tests
    out.heap_free = (uint32_t)esp_get_free_heap_size();
    out.heap_min_free = (uint32_t)esp_get_minimum_free_heap_size();
    out.heap_largest_block = (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    out.heap_total = (uint32_t)heap_caps_get_total_size(MALLOC_CAP_8BIT);
    copyCurrent(out.current);
    out.current.task[ALLOC_FAIL_TASK_LEN - 1] = '\0';
    out.has_previous = s_has_prev;
    if (s_has_prev) out.previous = s_prev;
}

} // namespace MemDiag
