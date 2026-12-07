#ifndef UPS_STATUS_LINE_H
#define UPS_STATUS_LINE_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/**
 * @brief One reading of the values shown in the [UPS] status line (US-129).
 *
 * Every value has its own flag: a field the UPS does not serve stays out of the line
 * instead of showing an invented 0 or "--" (issue #100).
 */
struct UpsStatusSample {
    char status[48] = {};   // ups.status text, as the consumer interface gives it
    bool hasCharge = false;
    float charge = 0.0f;    // battery.charge, %
    bool hasRuntime = false;
    float runtime = 0.0f;   // battery.runtime, seconds
    bool hasLoad = false;
    float load = 0.0f;      // ups.load, %
    bool hasInV = false;
    float inV = 0.0f;       // input.voltage, V
    bool hasOutV = false;
    float outV = 0.0f;      // output.voltage, V
};

/**
 * @brief When to write the [UPS] status line and how it reads (US-129).
 *
 * Pure logic, so it runs in the native unit tests. The line is due when there is no
 * previous line (boot, UPS reconnected), when ups.status changes, when a field appears
 * or disappears, when battery.charge moves by a whole point or the threshold voltage
 * (input.voltage, or output.voltage without it) by 5 V from the last written line;
 * otherwise once every 15 minutes. Runtime, load and the other voltage are shown but
 * never make the line due.
 */
class UpsStatusLine {
public:
    static const uint32_t REMINDER_MS = 15UL * 60UL * 1000UL;
    static constexpr float CHARGE_STEP = 1.0f;
    static constexpr float VOLTAGE_STEP = 5.0f;

    /** @brief Forgets the last line: the next sample is due. */
    void reset() { _hasLast = false; }

    /** @brief True when the line must be written for this sample now. */
    bool due(const UpsStatusSample& s, uint32_t now_ms) const {
        if (!_hasLast) return true;
        if (strcmp(s.status, _last.status) != 0) return true;
        if (presence(s) != presence(_last)) return true;
        if (s.hasCharge && fabsf(s.charge - _last.charge) >= CHARGE_STEP) return true;
        float v, lastV;
        if (thresholdVoltage(s, v) && thresholdVoltage(_last, lastV) &&
            fabsf(v - lastV) >= VOLTAGE_STEP) {
            return true;
        }
        // Unsigned difference: correct across the millis() wrap
        return (uint32_t)(now_ms - _lastMs) >= REMINDER_MS;
    }

    /** @brief Records the sample of the line just written. */
    void written(const UpsStatusSample& s, uint32_t now_ms) {
        _last = s;
        _lastMs = now_ms;
        _hasLast = true;
    }

    /**
     * @brief "[UPS] <status> | charge N% | runtime N min | load N% | in N V | out N V",
     * only the served fields, values rounded.
     * @return length written, always shorter than len (the text is cut to fit)
     */
    static size_t format(const UpsStatusSample& s, char* out, size_t len) {
        if (out == nullptr || len == 0) return 0;
        out[0] = '\0';
        size_t n = 0;
        append(out, len, n, "[UPS]");
        bool first = true;
        char piece[32];
        if (s.status[0] != '\0') addPiece(out, len, n, first, s.status);
        if (s.hasCharge) {
            snprintf(piece, sizeof(piece), "charge %ld%%", lroundf(s.charge));
            addPiece(out, len, n, first, piece);
        }
        if (s.hasRuntime) {
            snprintf(piece, sizeof(piece), "runtime %ld min", lroundf(s.runtime / 60.0f));
            addPiece(out, len, n, first, piece);
        }
        if (s.hasLoad) {
            snprintf(piece, sizeof(piece), "load %ld%%", lroundf(s.load));
            addPiece(out, len, n, first, piece);
        }
        if (s.hasInV) {
            snprintf(piece, sizeof(piece), "in %ld V", lroundf(s.inV));
            addPiece(out, len, n, first, piece);
        }
        if (s.hasOutV) {
            snprintf(piece, sizeof(piece), "out %ld V", lroundf(s.outV));
            addPiece(out, len, n, first, piece);
        }
        return n;
    }

private:
    static uint8_t presence(const UpsStatusSample& s) {
        return (uint8_t)((s.hasCharge ? 1 : 0) | (s.hasRuntime ? 2 : 0) | (s.hasLoad ? 4 : 0) |
                         (s.hasInV ? 8 : 0) | (s.hasOutV ? 16 : 0));
    }

    static bool thresholdVoltage(const UpsStatusSample& s, float& v) {
        if (s.hasInV) {
            v = s.inV;
            return true;
        }
        if (s.hasOutV) {
            v = s.outV;
            return true;
        }
        return false;
    }

    static void append(char* out, size_t len, size_t& n, const char* text) {
        if (n + 1 >= len) return;
        int w = snprintf(out + n, len - n, "%s", text);
        if (w < 0) return;
        size_t room = len - n - 1;
        n += ((size_t)w < room) ? (size_t)w : room;
    }

    static void addPiece(char* out, size_t len, size_t& n, bool& first, const char* text) {
        append(out, len, n, first ? " " : " | ");
        append(out, len, n, text);
        first = false;
    }

    UpsStatusSample _last;
    uint32_t _lastMs = 0;
    bool _hasLast = false;
};

#endif // UPS_STATUS_LINE_H
