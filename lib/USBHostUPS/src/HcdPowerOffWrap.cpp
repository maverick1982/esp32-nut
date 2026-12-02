// US-159, issue #120: hcd_port_command() seen through -Wl,--wrap=hcd_port_command (platformio.ini).
// The hub driver of ESP-IDF calls it from hub.c.obj as an undefined symbol, so the linker sends
// every hub command here. Only HCD_PORT_CMD_POWER_OFF changes: hub_root_stop() asserts on its
// result, and a refusal (pending port event, or a port already off) rebooted the board with a
// PANIC in ups_poll. The refusal becomes ESP_OK and is classified and counted; it is never
// tried again (PortPowerOffGuard.h explains why, ADR 0015).
#if defined(ESP_PLATFORM)

#include <atomic>
#include "esp_err.h"
#include "PortPowerOffGuard.h"

namespace {
std::atomic<uint32_t> s_refused{0};
std::atomic<uint8_t> s_last{static_cast<uint8_t>(PortPowerOffGuard::Refusal::NONE)};
std::atomic<bool> s_simulated{false};
// The root port, as the hub passes it: the only HCD port of these boards (rootPortEnabled())
std::atomic<void*> s_root_port{nullptr};

void recordRefusal(PortPowerOffGuard::Refusal r, bool simulated) {
    s_last.store(static_cast<uint8_t>(r));
    s_simulated.store(simulated);
    s_refused.fetch_add(1); // last: the reader sees the kind once the count has moved
}
} // namespace

extern "C" {
// ESP-IDF 5.5.5 components/usb/private_include/hcd.h: hcd_port_handle_t is a void pointer, and
// hcd_port_cmd_t and hcd_port_state_t are C enums, passed and returned as int
typedef void* hcd_port_handle_t;
esp_err_t __real_hcd_port_command(hcd_port_handle_t port_hdl, int command);
int hcd_port_get_state(hcd_port_handle_t port_hdl);

// Runs in the caller's task: the poll task for hub_root_stop(), the USB Host library task for
// the other commands of the hub. Outside the critical sections of the hub (hub_root_stop() has
// left its own before the call), so it could block, but it does not: no log, no wait, no lock.
esp_err_t __wrap_hcd_port_command(hcd_port_handle_t port_hdl, int command) {
    s_root_port.store(port_hdl);
    esp_err_t ret = __real_hcd_port_command(port_hdl, command);
    if (command != PortPowerOffGuard::CMD_POWER_OFF) return ret;
    if (ret != ESP_OK) {
        recordRefusal(PortPowerOffGuard::classify(false, hcd_port_get_state(port_hdl)), false);
        return ESP_OK;
    }
#if defined(NUT_TEST_PORT_OFF_REFUSED) && NUT_TEST_PORT_OFF_REFUSED
    // Test build: the power off went through, but the refusal path runs as well. The port is
    // NOT_POWERED now, so this is an ALREADY_OFF with the log line and the counter of a real one
    recordRefusal(PortPowerOffGuard::classify(false, hcd_port_get_state(port_hdl)), true);
#endif
    return ESP_OK;
}
} // extern "C"

uint32_t portOffRefusedCount() { return s_refused.load(); }

PortPowerOffGuard::Refusal portOffLastRefusal() {
    return static_cast<PortPowerOffGuard::Refusal>(s_last.load());
}

bool portOffRefusalSimulated() { return s_simulated.load(); }

// hcd_port_get_state() only reads the state under the HCD spinlock: safe from the poll task.
// False until the hub has sent its first command (the port reset of the first connection).
bool rootPortEnabled() {
    void* port = s_root_port.load();
    return port && hcd_port_get_state(port) == PortPowerOffGuard::HCD_STATE_ENABLED;
}

#endif // ESP_PLATFORM
