#ifndef STUCK_CANCEL_POLICY_H
#define STUCK_CANCEL_POLICY_H

#include <stdint.h>

/**
 * @brief First step of the recovery of a stuck control transfer: cancel it on EP0
 *        instead of power-cycling the root port (US-157, issues #78 and #120, ADR 0008).
 *
 * Pure logic, so it runs in the native unit tests, like PortCyclePolicy and LinkMonitor.
 *
 * Some APC Smart-UPS now and then leave a GET_REPORT unanswered. US-122 recovers it with
 * a root port power cycle, which works almost always: in #78 the 40th cycle in 34 h lost
 * the UPS until someone plugged the cable again. Halting, flushing and clearing the EP0
 * default pipe hands the stuck URB back as CANCELED without detaching the device; the
 * SETUP of the next request resets EP0 on the UPS side, as libusb does on Linux.
 *
 * The owner asks onStuck() when LinkMonitor wants a restart for a stuck control transfer:
 * - CANCEL_EP0: cancel the stuck transfer on EP0 and wait for the control pipe to answer
 *   again (onProven);
 * - WAIT: a cancel was issued less than SETTLE_MS ago, let its callback arrive;
 * - PORT_CYCLE: fall back to the US-122 port power cycle (PortCyclePolicy), because the
 *   cancel is not available, the request after the cancel got stuck too, or
 *   MAX_CANCELS_PER_WINDOW cancels were already issued in the last WINDOW_MS.
 */
class StuckCancelPolicy {
public:
    enum class Decision : uint8_t { CANCEL_EP0, WAIT, PORT_CYCLE };

    static const uint32_t SETTLE_MS = 1000;
    static const uint8_t MAX_CANCELS_PER_WINDOW = 12;
    static const uint32_t WINDOW_MS = 3600000;

    StuckCancelPolicy()
        : _count(0), _next(0), _pending(false), _cancelAt(0), _cancelsSinceBoot(0) {}

    Decision onStuck(uint32_t now, bool cancelAvailable) {
        if (!cancelAvailable) return Decision::PORT_CYCLE;
        if (_pending) {
            // Unsigned difference: wrap-safe
            if ((now - _cancelAt) < SETTLE_MS) return Decision::WAIT;
            // Stuck again after the cancel: the cancel did not help
            _pending = false;
            return Decision::PORT_CYCLE;
        }
        // _next is the oldest stamp once the ring is full
        if (_count == MAX_CANCELS_PER_WINDOW && (now - _stamps[_next]) < WINDOW_MS) {
            return Decision::PORT_CYCLE;
        }
        _stamps[_next] = now;
        _next = (uint8_t)((_next + 1) % MAX_CANCELS_PER_WINDOW);
        if (_count < MAX_CANCELS_PER_WINDOW) _count++;
        if (_cancelsSinceBoot < 0xFFFFFFFFu) _cancelsSinceBoot++;
        _pending = true;
        _cancelAt = now;
        return Decision::CANCEL_EP0;
    }

    // The control pipe answered again: true (with the ms since the cancel) only when a
    // cancel was pending
    bool onProven(uint32_t now, uint32_t& elapsedMs) {
        if (!_pending) return false;
        _pending = false;
        elapsedMs = now - _cancelAt;
        return true;
    }

    // The cancel failed, the port is being cycled or the device went away
    void clearPending() { _pending = false; }

    bool pending() const { return _pending; }
    uint32_t cancelsSinceBoot() const { return _cancelsSinceBoot; }

private:
    uint32_t _stamps[MAX_CANCELS_PER_WINDOW];
    uint8_t _count;
    uint8_t _next;
    bool _pending;
    uint32_t _cancelAt;
    uint32_t _cancelsSinceBoot;
};

#endif // STUCK_CANCEL_POLICY_H
