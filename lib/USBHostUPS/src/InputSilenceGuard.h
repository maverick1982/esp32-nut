#ifndef INPUT_SILENCE_GUARD_H
#define INPUT_SILENCE_GUARD_H

#include <stdint.h>

/**
 * A silent interrupt pipe on a UPS whose silence means frozen values (issue #138).
 *
 * The Back-UPS BX750MI sends about 18 INPUT reports per second. It can come back from a
 * USB port power cycle (US-122) without sending any, while it answers GET_REPORT with
 * the values of that moment, until the cable is unplugged. Its continuous stream is never
 * "periodic" for the InputWatchdog (one endless burst), and the poll covers its INPUT
 * values (US-123), so nothing noticed: before v1.14.0 the restarts of issue #60 cleared
 * the state.
 *
 * reset() at the claim counts as the last report. With silenceMs set:
 * - the data is stale until the first INPUT report after the claim, and again after a
 *   silence of silenceMs, so a UPS that never sends one is never "healthy" for the
 *   RestartPolicy, which then walks its ladder up to degraded mode instead of looping;
 * - after silenceMs the owner asks for a system restart, once. No interface restart
 *   first: on the BX750MI it never brought the reports back (bx-frozen-v2 log of
 *   2026-11-11, 0 of 2), while the system restart did both times.
 * silenceMs 0 (every other UPS) turns the guard off. Pure logic: the owner passes the
 * time and acts.
 *
 * US-194: the guard also covers the claim after a port cycle that recovered a silence found
 * by the InputWatchdog. The claim makes the watchdog forget the period, and without reports
 * it never acts again. expectAfterCycle() keeps the threshold it had learned: from the claim
 * of that cycle to the first INPUT report the guard works as above with that threshold. The
 * silenceMs of the driver comes first.
 */
class InputSilenceGuard {
public:
    enum class Action : uint8_t { NONE, RESTART };

    InputSilenceGuard() { reset(0); }

    // Claim of a device: the silence is counted from now
    // ourCycle: the claim ends our port cycle, so the reports announced with
    // expectAfterCycle() are expected from now on. Any other claim drops them
    void reset(uint32_t now, bool ourCycle = false) {
        if (ourCycle) _expectActive = _expectedMs != 0;
        else forgetExpected();
        _seenInput = false;
        _lastInputMs = now;
        _restartAsked = false;
    }

    // ts: when the HID task received the report
    void onInput(uint32_t ts) {
        if (_expectActive) forgetExpected();
        _seenInput = true;
        _lastInputMs = ts;
        _restartAsked = false;
    }

    // Before a port cycle for a silence: the reports must be back within ms from its claim
    void expectAfterCycle(uint32_t ms) {
        _expectedMs = ms;
        _expectActive = false;
    }
    void forgetExpected() {
        _expectedMs = 0;
        _expectActive = false;
    }
    // Waiting for the first report after that cycle
    bool expecting() const { return _silenceMs == 0 && _expectActive; }

    // Set by the owner from the driver before each tick(); 0 = off
    void setSilenceMs(uint32_t ms) { _silenceMs = ms; }
    uint32_t silenceMs() const { return _silenceMs; }
    bool seenInput() const { return _seenInput; }

    // No report for silenceMs since the last one, or since the claim
    bool isSilent(uint32_t now) const {
        const uint32_t limit = limitMs();
        if (limit == 0) return false;
        // Signed: a report stamped by the HID task after the owner read the time
        int32_t quiet = (int32_t)(now - _lastInputMs);
        return quiet >= 0 && (uint32_t)quiet >= limit;
    }

    // The values cannot be trusted: no report yet since the claim, or a silence
    bool isStale(uint32_t now) const {
        return limitMs() != 0 && (!_seenInput || isSilent(now));
    }

    uint32_t silentForMs(uint32_t now) const {
        return isSilent(now) ? now - _lastInputMs : 0;
    }

    Action tick(uint32_t now) {
        if (_restartAsked || !isSilent(now)) return Action::NONE;
        _restartAsked = true;
        return Action::RESTART;
    }

private:
    // The threshold in force: of the driver, or of the wait after a cycle; 0 = off
    uint32_t limitMs() const { return expecting() ? _expectedMs : _silenceMs; }

    uint32_t _silenceMs = 0;
    uint32_t _expectedMs = 0;   // expectAfterCycle(), 0 = nothing expected
    bool _expectActive = false; // from the claim that ends the cycle
    bool _seenInput;
    uint32_t _lastInputMs;
    bool _restartAsked;
};

#endif // INPUT_SILENCE_GUARD_H
