#ifndef USB_TRAFFIC_SUMMARY_H
#define USB_TRAFFIC_SUMMARY_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "BoundedText.h"

/** @brief Counters of the USB traffic summary line (review S1). */
struct UsbTrafficCounts {
    uint32_t input = 0;        // complete INPUT reports
    uint32_t in_packets = 0;   // INPUT events from the HID task, before reassembly
    uint32_t get_ok = 0;
    uint32_t get_failed = 0;
    uint32_t diag_empty = 0;   // empty answers of the export read (US-119)
    uint32_t port_cycles = 0;  // USB port power cycles (US-122, US-141)
    uint32_t ep0_cancels = 0;  // EP0 cancels of a stuck transfer (US-157)
    uint32_t qx_ok = 0;        // Q* transfers (US-136)
    uint32_t qx_failed = 0;

    /** @brief Something to report: without any traffic or error there is no line. */
    bool any() const {
        return input || in_packets || get_ok || get_failed || diag_empty || port_cycles ||
               ep0_cancels || qx_ok || qx_failed;
    }
};

/**
 * @brief The "[USB] Last N s: ..." traffic summary line.
 *
 * Pure logic, so it runs in the native unit tests.
 */
class UsbTrafficSummary {
public:
    /**
     * @brief "[USB] Last N s: I INPUT reports (P packets), G GET_REPORT ok, F failed", then
     * the empty answers of the export read, the USB port power cycles, the EP0 cancels and
     * the Q* transfers, each only when there are some: without them the line stays as before.
     * @return length written, always shorter than len (the text is cut to fit)
     */
    static size_t format(const UsbTrafficCounts& c, uint32_t seconds, char* out, size_t len) {
        if (out == nullptr || len == 0) return 0;
        out[0] = '\0';
        size_t n = 0;
        char piece[96];
        snprintf(piece, sizeof(piece), "[USB] Last %u s: %u INPUT reports (%u packets), %u GET_REPORT ok, %u failed",
                 (unsigned)seconds, (unsigned)c.input, (unsigned)c.in_packets, (unsigned)c.get_ok,
                 (unsigned)c.get_failed);
        boundedAppend(out, len, n, piece);
        if (c.diag_empty) {
            snprintf(piece, sizeof(piece), ", %u empty (export read)", (unsigned)c.diag_empty);
            boundedAppend(out, len, n, piece);
        }
        if (c.port_cycles) {
            snprintf(piece, sizeof(piece), ", %u USB port power cycles", (unsigned)c.port_cycles);
            boundedAppend(out, len, n, piece);
        }
        if (c.ep0_cancels) {
            snprintf(piece, sizeof(piece), ", %u EP0 cancels", (unsigned)c.ep0_cancels);
            boundedAppend(out, len, n, piece);
        }
        if (c.qx_ok || c.qx_failed) {
            snprintf(piece, sizeof(piece), ", %u Q* transfers ok, %u failed", (unsigned)c.qx_ok,
                     (unsigned)c.qx_failed);
            boundedAppend(out, len, n, piece);
        }
        return n;
    }
};

#endif // USB_TRAFFIC_SUMMARY_H
