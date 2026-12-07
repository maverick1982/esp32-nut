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

    /** @brief Errors of the link; the empty answers of the export read are not errors. */
    bool errors() const { return get_failed || qx_failed || port_cycles || ep0_cancels; }

    void add(const UsbTrafficCounts& o) {
        input += o.input;
        in_packets += o.in_packets;
        get_ok += o.get_ok;
        get_failed += o.get_failed;
        diag_empty += o.diag_empty;
        port_cycles += o.port_cycles;
        ep0_cancels += o.ep0_cancels;
        qx_ok += o.qx_ok;
        qx_failed += o.qx_failed;
    }
};

/**
 * @brief The "[USB] Last N s: ..." traffic summary line and when it is written (US-165).
 *
 * Pure logic, so it runs in the native unit tests. The counters of every minute add up;
 * the line is due at the end of the first minute with traffic after the boot, at the end
 * of every minute with an error, and otherwise once an hour. N is the seconds the line
 * sums up. Without traffic or errors there is no line and the sum starts again, as the
 * minute line did before. Times are millis(): unsigned differences, correct across the wrap.
 */
class UsbTrafficSummary {
public:
    static const uint32_t REMINDER_MS = 60UL * 60UL * 1000UL;

    /** @brief Adds the counters of the minute just ended; true when the line is due now. */
    bool endMinute(const UsbTrafficCounts& minute, uint32_t now) {
        _totals.add(minute);
        if (!_totals.any()) {
            _since = now;
            return false;
        }
        return _first || minute.errors() || (uint32_t)(now - _since) >= REMINDER_MS;
    }

    /** @brief Counters since the last line. */
    const UsbTrafficCounts& totals() const { return _totals; }

    /** @brief Seconds since the last line: the N of "[USB] Last N s". */
    uint32_t seconds(uint32_t now) const { return (uint32_t)(now - _since) / 1000UL; }

    /** @brief The line was written: the sum starts again. */
    void written(uint32_t now) {
        _totals = UsbTrafficCounts();
        _since = now;
        _first = false;
    }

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

private:
    UsbTrafficCounts _totals;
    uint32_t _since = 0;  // the boot, then the last line (or the last empty minute)
    bool _first = true;
};

#endif // USB_TRAFFIC_SUMMARY_H
