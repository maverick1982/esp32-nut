#ifndef COPROCESSOR_VERDICT_H
#define COPROCESSOR_VERDICT_H

#include <stdint.h>
#include <stdio.h>

// What the start of the Wi-Fi coprocessor went through at boot (ADR 0016, section 2)
struct CoprocessorSteps {
    bool pins_ok = false;       // the Wi-Fi library took the SDIO pins
    bool task_started = false;  // the start task exists
    bool timed_out = false;     // no outcome within timeout_ms
    bool init_ok = false;       // ESP-Hosted started (hostedInitWiFi())
    bool request_ok = false;    // the coprocessor replied to a first request
    uint32_t timeout_ms = 0;
};

/**
 * @brief Whether the Wi-Fi coprocessor answered at boot, and why not (ADR 0016, section 2).
 *
 * Pure logic. hostedInitWiFi() returns true once ESP-Hosted reconfigures its transport, also
 * with no coprocessor at all (josch0's test with the C6 clock moved, PR #167, 2026-12-08):
 * only a reply to a first request proves the link. The reason goes to the System Log and the
 * board page (WifiCoprocessorStatus::error, 64 bytes).
 */
struct CoprocessorVerdict {
    bool answered = false;
    char reason[64] = "";

    static CoprocessorVerdict decide(const CoprocessorSteps& s) {
        CoprocessorVerdict v;
        if (!s.pins_ok) {
            snprintf(v.reason, sizeof(v.reason), "SDIO pins refused by the Wi-Fi library");
        } else if (!s.task_started) {
            snprintf(v.reason, sizeof(v.reason), "no memory for the start of the coprocessor");
        } else if (s.timed_out) {
            snprintf(v.reason, sizeof(v.reason), "no answer within %u s", (unsigned)(s.timeout_ms / 1000));
        } else if (!s.init_ok) {
            snprintf(v.reason, sizeof(v.reason), "ESP-Hosted did not start");
        } else if (!s.request_ok) {
            snprintf(v.reason, sizeof(v.reason), "no reply to the first request");
        } else {
            v.answered = true;
        }
        return v;
    }
};

#endif  // COPROCESSOR_VERDICT_H
