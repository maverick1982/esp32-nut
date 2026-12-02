#ifndef PORT_POWER_OFF_GUARD_H
#define PORT_POWER_OFF_GUARD_H

#include <stdint.h>

/**
 * @brief A refused power off of the root port, accepted instead of aborting (US-159, issue #120).
 *
 * Pure logic, so it runs in the native unit tests, like PortPowerOnRetry.
 *
 * usb_host_lib_set_root_port_power(false) runs hub_root_stop() (ESP-IDF 5.5.5, hub.c:651-668):
 * it sets the hub state to NOT_POWERED, then sends HCD_PORT_CMD_POWER_OFF and asserts that the
 * command succeeded. hcd_port_command() refuses it with ESP_ERR_INVALID_STATE when a port event
 * raised by the ISR is still pending (hcd_dwc.c:1457), or when the HCD port is already
 * NOT_POWERED (hcd_dwc.c:1225-1239). On a Smart-UPS 1500 the assert rebooted the board with a
 * PANIC in ups_poll (issue #120, v1.18.0).
 *
 * -Wl,--wrap=hcd_port_command (HcdPowerOffWrap.cpp) turns that refusal into ESP_OK. It must not
 * try the power off again: with the port in RECOVERY, a second POWER_OFF would leave it
 * NOT_POWERED, and root_port_recycle() aborts on that state once the USBH frees the device
 * (hub.c:480-497). Accepting the refusal leaves the stack on the path it takes today:
 *   - NOT_POWERED: the port is off already, as the hub believes;
 *   - RECOVERY: a disconnection, a port error or an overcurrent is pending
 *     (_intr_hdlr_hprt(), hcd_dwc.c:771-830). The hub handles it with the root port state
 *     NOT_POWERED, and hcd_port_recover() brings the HCD port to NOT_POWERED without powering
 *     it on (root_port_req(), hub.c:460-475): as after an accepted power off;
 *   - any other state: the pending event is a connection (the ISR does not change the state for
 *     it). The hub resets and enumerates the device, and the port never went off.
 */
namespace PortPowerOffGuard {

// Copies of ESP-IDF 5.5.5 components/usb/private_include/hcd.h, a private header that the
// Arduino libraries do not ship: check them again at every pioarduino or ESP-IDF update (ADR 0015)
static const int CMD_POWER_OFF = 1; // hcd_port_cmd_t: HCD_PORT_CMD_POWER_OFF

// hcd_port_state_t (HCD_PORT_STATE_*). Prefixed: Arduino defines DISABLED as a macro
enum HcdState : uint8_t {
    HCD_STATE_NOT_POWERED = 0,
    HCD_STATE_DISCONNECTED = 1,
    HCD_STATE_DISABLED = 2,
    HCD_STATE_RESETTING = 3,
    HCD_STATE_SUSPENDED = 4,
    HCD_STATE_RESUMING = 5,
    HCD_STATE_ENABLED = 6,
    HCD_STATE_RECOVERY = 7,
};

enum class Refusal : uint8_t { NONE, ALREADY_OFF, RECOVERY, PENDING_EVENT };

/**
 * @param accepted the power off succeeded
 * @param hcdState hcd_port_get_state() right after the refusal
 * @return the kind of refusal; there is no outcome that asks for another power off
 */
inline Refusal classify(bool accepted, int hcdState) {
    if (accepted) return Refusal::NONE;
    if (hcdState == HCD_STATE_NOT_POWERED) return Refusal::ALREADY_OFF;
    if (hcdState == HCD_STATE_RECOVERY) return Refusal::RECOVERY;
    return Refusal::PENDING_EVENT;
}

inline const char* refusalName(Refusal r) {
    switch (r) {
    case Refusal::ALREADY_OFF:   return "NOT_POWERED";
    case Refusal::RECOVERY:      return "RECOVERY";
    case Refusal::PENDING_EVENT: return "pending event";
    default:                     return "none";
    }
}

inline const char* refusalExplanation(Refusal r) {
    switch (r) {
    case Refusal::ALREADY_OFF:   return "the port was already off";
    case Refusal::RECOVERY:      return "the USB stack completes the disconnection";
    case Refusal::PENDING_EVENT: return "a port event is pending, the USB stack handles it first";
    default:                     return "";
    }
}

} // namespace PortPowerOffGuard

#if defined(ESP_PLATFORM)
// HcdPowerOffWrap.cpp: refusals since the boot, the last kind, and (NUT_TEST_PORT_OFF_REFUSED
// test build) whether the last one was simulated
uint32_t portOffRefusedCount();
PortPowerOffGuard::Refusal portOffLastRefusal();
bool portOffRefusalSimulated();
// The HCD root port is ENABLED: a device is active on it, so the port is powered
bool rootPortEnabled();
#endif

#endif // PORT_POWER_OFF_GUARD_H
