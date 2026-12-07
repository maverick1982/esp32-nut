#ifndef UPS_EVENT_LOG_H
#define UPS_EVENT_LOG_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "BoundedText.h"
#include "UpsStatusSample.h"
#include "UpsStatusTokens.h"

/**
 * @brief When to write the WARN event lines of a power outage, and how they read (US-130).
 *
 * Pure logic, so it runs in the native unit tests. The events come from the OB and LB
 * words of ups.status, the text the NUT clients see:
 *
 * - OB appearing: On battery; LB appearing: Low battery, once while LB stays; OB going
 *   away: Power restored, with the outage duration when the board saw it start;
 * - the first reading after reset() (boot, UPS reconnected) writes nothing on line, and
 *   an LB already there counts as reported; on battery it writes On battery, and the
 *   outage start stays unknown.
 *
 * Only the fields the UPS serves are written (issue #100).
 */
class UpsEventLog {
public:
    static const uint8_t ON_BATTERY = 1;
    static const uint8_t LOW_BATTERY = 2;
    static const uint8_t POWER_RESTORED = 4;

    /** @brief UPS gone or data not available: the next reading is a first reading. */
    void reset() { _first = true; }

    /**
     * @param status ups.status, words separated by spaces (nullptr: no word)
     * @return the events due now, ON_BATTERY | LOW_BATTERY | POWER_RESTORED bits
     */
    uint8_t update(const char* status, uint32_t now_ms) {
        const bool ob = upsStatusHasToken(status, "OB");
        const bool lb = upsStatusHasToken(status, "LB");
        uint8_t events = 0;
        if (_first) {
            _first = false;
            _startSeen = false;
            if (ob) events |= ON_BATTERY;
            if (ob && lb) events |= LOW_BATTERY;
        } else {
            if (ob && !_onBattery) {
                events |= ON_BATTERY;
                _startSeen = true;
                _startMs = now_ms;
            }
            if (lb && !_lowBattery) events |= LOW_BATTERY;
            if (!ob && _onBattery) events |= POWER_RESTORED;
        }
        _onBattery = ob;
        _lowBattery = lb;
        return events;
    }

    /** @brief The board saw the outage start: read with the POWER_RESTORED event. */
    bool outageStartSeen() const { return _startSeen; }

    /** @brief Milliseconds since the outage start (unsigned: correct across the wrap). */
    uint32_t outageMs(uint32_t now_ms) const { return (uint32_t)(now_ms - _startMs); }

    /** @brief "[UPS] On battery: input N V, charge N%, runtime N min". */
    static size_t formatOnBattery(const UpsStatusSample& s, char* out, size_t len) {
        if (!start(out, len)) return 0;
        size_t n = 0;
        boundedAppend(out, len, n, "[UPS] On battery");
        bool first = true;
        addInput(s, out, len, n, first);
        addCharge(s, out, len, n, first);
        addRuntime(s, out, len, n, first);
        return n;
    }

    /** @brief "[UPS] Low battery: charge N%, runtime N min". */
    static size_t formatLowBattery(const UpsStatusSample& s, char* out, size_t len) {
        if (!start(out, len)) return 0;
        size_t n = 0;
        boundedAppend(out, len, n, "[UPS] Low battery");
        bool first = true;
        addCharge(s, out, len, n, first);
        addRuntime(s, out, len, n, first);
        return n;
    }

    /** @brief "[UPS] Power restored after 3 min 12 s, charge N%" (no "after" when unseen). */
    static size_t formatPowerRestored(const UpsStatusSample& s, bool startSeen, uint32_t outage_ms,
                                      char* out, size_t len) {
        if (!start(out, len)) return 0;
        size_t n = 0;
        boundedAppend(out, len, n, "[UPS] Power restored");
        if (startSeen) {
            char duration[40];
            formatDuration(outage_ms, duration, sizeof(duration));
            boundedAppend(out, len, n, " after ");
            boundedAppend(out, len, n, duration);
        }
        if (s.hasCharge) {
            char piece[24];
            snprintf(piece, sizeof(piece), ", charge %ld%%", lroundf(s.charge));
            boundedAppend(out, len, n, piece);
        }
        return n;
    }

private:
    static bool start(char* out, size_t len) {
        if (out == nullptr || len == 0) return false;
        out[0] = '\0';
        return true;
    }

    // "45 s", "3 min 12 s", "1 h 0 min 5 s": leading zero units left out, whole seconds
    static void formatDuration(uint32_t ms, char* out, size_t len) {
        const unsigned long secs = ms / 1000UL;
        const unsigned long h = secs / 3600UL;
        const unsigned long m = (secs % 3600UL) / 60UL;
        const unsigned long s = secs % 60UL;
        if (h > 0) {
            snprintf(out, len, "%lu h %lu min %lu s", h, m, s);
        } else if (m > 0) {
            snprintf(out, len, "%lu min %lu s", m, s);
        } else {
            snprintf(out, len, "%lu s", s);
        }
    }

    static void addField(char* out, size_t len, size_t& n, bool& first, const char* text) {
        boundedAppend(out, len, n, first ? ": " : ", ");
        boundedAppend(out, len, n, text);
        first = false;
    }

    static void addInput(const UpsStatusSample& s, char* out, size_t len, size_t& n, bool& first) {
        if (!s.hasInV) return;
        char piece[24];
        snprintf(piece, sizeof(piece), "input %ld V", lroundf(s.inV));
        addField(out, len, n, first, piece);
    }

    static void addCharge(const UpsStatusSample& s, char* out, size_t len, size_t& n, bool& first) {
        if (!s.hasCharge) return;
        char piece[24];
        snprintf(piece, sizeof(piece), "charge %ld%%", lroundf(s.charge));
        addField(out, len, n, first, piece);
    }

    static void addRuntime(const UpsStatusSample& s, char* out, size_t len, size_t& n, bool& first) {
        if (!s.hasRuntime) return;
        char piece[24];
        snprintf(piece, sizeof(piece), "runtime %ld min", lroundf(s.runtime / 60.0f));
        addField(out, len, n, first, piece);
    }

    bool _first = true;
    bool _onBattery = false;
    bool _lowBattery = false;
    bool _startSeen = false;
    uint32_t _startMs = 0;
};

#endif // UPS_EVENT_LOG_H
