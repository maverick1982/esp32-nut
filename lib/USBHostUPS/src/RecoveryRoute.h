#ifndef RECOVERY_ROUTE_H
#define RECOVERY_ROUTE_H

#include <stdint.h>

/**
 * @brief How the host recovers a UPS that stopped answering (US-194, ADR 0008).
 *
 * Pure logic, so it runs in the native unit tests.
 *
 * An interface restart halts the interrupt IN endpoint. On a running endpoint
 * usb_host_endpoint_halt() waits for an interrupt of the channel with no time limit, and may
 * never return (espressif/esp-usb#633): the poll task would stay blocked until the task
 * watchdog restarts the board. So the interface is restarted only after an error of the IN
 * endpoint, which has stopped it already. In the other cases the USB port is power-cycled:
 * with the port off the same function does not wait.
 *
 * A Q* transport without interrupt IN (US-136) has no endpoint to stop: only its driver starts
 * again.
 */
namespace RecoveryRoute {

enum class Cause : uint8_t {
    INPUT_ERROR,    // InputErrorBackoff: a transfer of the IN endpoint failed
    CONTROL_SILENT, // LinkMonitor: no answer on the control pipe, no transfer stuck
    INPUT_SILENT    // InputWatchdog: the INPUT reports of a periodic UPS stopped
};

enum class Action : uint8_t { RESTART_INTERFACE, CYCLE_PORT, RESTART_DRIVER };

inline Action route(Cause cause, bool usesInputEndpoint) {
    if (!usesInputEndpoint) return Action::RESTART_DRIVER;
    return cause == Cause::INPUT_ERROR ? Action::RESTART_INTERFACE : Action::CYCLE_PORT;
}

} // namespace RecoveryRoute

#endif // RECOVERY_ROUTE_H
