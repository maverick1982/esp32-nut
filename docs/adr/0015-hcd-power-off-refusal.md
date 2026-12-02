---
type: decision
title: "Refused USB Port Power Off Accepted Through a Wrap of hcd_port_command"
description: "Documento ADR: Refused USB Port Power Off Accepted Through a Wrap of hcd_port_command"
tags: [adr, decision, usb, esp-idf, port-cycle, issue-120]
---
# Refused USB Port Power Off Accepted Through a Wrap of hcd_port_command

* **ADR ID:** 0015
* **Status:** Accepted
* **Date:** 2026-12-02
* **Authors:** @maverick1982, Claude
* **Extends:** ADR 0008 (control pipe recovery: the USB port power cycle of US-121, US-122, US-139)
* **Related:** US-159, issue #120

## Context and Problem Statement

The firmware power-cycles the USB root port to get a UPS back: when it did not enumerate (`EnumWatchdog`, US-121 and US-139) and when a control transfer is stuck (`PortCyclePolicy`, US-122). The cycle calls `usb_host_lib_set_root_port_power(false)`, which runs `hub_root_stop()` of ESP-IDF 5.5.5 (`components/usb/hub.c:651-668`):

```c
p_hub_driver_obj->dynamic.root_port_state = ROOT_PORT_STATE_NOT_POWERED;
...
const esp_err_t ret = hcd_port_command(root_port_hdl, HCD_PORT_CMD_POWER_OFF);
assert(ret == ESP_OK);
```

On a Smart-UPS 1500 (issue #120, v1.18.0) this assert rebooted the board with a PANIC in `ups_poll`. The backtrace, decoded with the v1.18.0 ELF, is `__assert_func` ← `hub_root_stop` (hub.c:666) ← `usb_host_lib_set_root_port_power` ← `USBHostUPS::cycleRootPort` ← `serviceEnumWatchdog` ← `poll_task`.

`hcd_port_command()` refuses `POWER_OFF` with `ESP_ERR_INVALID_STATE` in two cases:

1. A port event raised by the ISR is still pending (`port->flags.event_pending`, `hcd_dwc.c:1457`), because the USB Host library task has not handled it yet in `usb_host_lib_handle_events()`. A disconnection, a port error or an overcurrent also moves the HCD port to `RECOVERY` in the ISR (`_intr_hdlr_hprt()`, `hcd_dwc.c:771-830`); a connection leaves the state as it is.
2. The HCD port is already `NOT_POWERED` (`_port_cmd_power_off()`, `hcd_dwc.c:1225-1239`).

The first case is a race between the UPS dropping off or reappearing on the bus and our cycle. `hub.c` is compiled into the precompiled `libusb.a` of pioarduino 55.03.312-1, so the assert cannot be patched or compiled out.

How can the port cycle never abort the board, without leaving the USB stack in a state it cannot leave?

## Considered Options

* **Power off from the USB Host library task**, right after `usb_host_lib_handle_events()`. It narrows the window but does not close it: the ISR can raise an event between the two calls.
* **Try the power off again** until it is accepted. With the port in `RECOVERY`, a second `POWER_OFF` moves it to `NOT_POWERED`. When the USBH frees the device, `root_port_recycle()` (`hub.c:480-497`) accepts only `ENABLED` or `RECOVERY` and calls `abort()` on any other state. The retry swaps one abort for another.
* **Uninstall and reinstall the USB host library** instead of a port cycle. It needs every client deregistered (`hid_host`, the serial driver, ours) and touches the whole USB lifecycle for a rare race.
* **Wrap `hcd_port_command`** with `-Wl,--wrap` and accept a refused `POWER_OFF`.

## Decision Outcome

Chosen option: "Wrap `hcd_port_command`", because it makes the assert impossible instead of rare, and it leaves the stack on the path it already takes after an accepted power off.

`hub.c.obj` calls `hcd_port_command` as an undefined symbol (`nm`: `U hcd_port_command` in the esp32s3, esp32p4 and esp32p4_es libraries), so `-Wl,--wrap=hcd_port_command` sends every hub command to `__wrap_hcd_port_command` (`lib/USBHostUPS/src/HcdPowerOffWrap.cpp`). It is the same mechanism as `--wrap=esp_core_dump_write` (ADR 0008) and `--wrap=dhcp_set_ntp_servers` (US-145).

* Every command other than `HCD_PORT_CMD_POWER_OFF` goes to `__real_hcd_port_command` unchanged. In ESP-IDF 5.5.5 only `hub_root_stop()` sends `POWER_OFF`.
* A refused `POWER_OFF` returns `ESP_OK`, it is never tried again, and it is classified from `hcd_port_get_state()` (`PortPowerOffGuard.h`, pure logic with native tests):
  * `NOT_POWERED`: the port is off already, as the hub believes.
  * `RECOVERY`: the hub handles the pending event with its root port state already `NOT_POWERED`. The device is reported gone, `root_port_recycle()` finds `RECOVERY`, and `root_port_req()` runs `hcd_port_recover()`, which brings the HCD port to `NOT_POWERED` without powering it on (`hub.c:460-475`). This is the path of an accepted power off, and `PortPowerOnRetry` already waits for it.
  * Any other state: the pending event is a connection. The hub resets the port and enumerates the device, so the port never went off. The power on that the cycle keeps retrying would be refused for good (`hub_root_start()` wants `NOT_POWERED`), so an enumerated device cancels it (`PortPowerOnRetry::cancel()`), but only while the HCD port is `ENABLED` (`rootPortEnabled()`, from the port handle the wrapper sees). An event queued before the cycle must not cancel a power on that waits for the port to leave `RECOVERY`, or the port would stay off.
* The wrapper does not log, wait or lock: it runs inside `hub_root_stop()` (poll task) and inside the hub's own commands (USB Host library task). It counts the refusals and keeps the last kind. `USBHostUPS::cycleRootPort()` logs a WARN with the kind, and the USB Diagnostics export has `port_off_refused`.
* A refusal counts as a port cycle: the port goes off through the recovery, or the UPS comes back by itself. `EnumWatchdog`, `PortCyclePolicy` and `port_cycles` do not change.

## Consequences

### Positive

* No path of the port cycle can reach the assert of `hub_root_stop()`: no PANIC, no reboot, no gap in the NUT data for that race.
* An accepted power off behaves exactly as before.
* The refusals are visible: a WARN line with the HCD state and a counter in the export.

### Negative

* The code depends on private details of ESP-IDF: the `hcd_port_cmd_t` and `hcd_port_state_t` values copied from `private_include/hcd.h`, the fact that `hub.c` calls `hcd_port_command` across objects, and the behavior of `root_port_recycle()` and `root_port_req()`.
* The race itself cannot be reproduced on demand. The `RECOVERY` and connection branches are covered by native tests and by this reading of the sources; on the board the `NUT_TEST_PORT_OFF_REFUSED` test build runs the refusal path after an accepted power off.

## Impact on Agent Implementation

* At every pioarduino or ESP-IDF update, check again in `components/usb`: `hub_root_stop()`, `hub_root_start()`, `root_port_recycle()` and `root_port_req()` in `hub.c`, `hcd_port_command()` and `_intr_hdlr_hprt()` in `hcd_dwc.c`, and the enum values in `private_include/hcd.h` (fixed by `test_port_power_off_guard`). If the assert goes away or `hub_root_stop()` handles the refusal itself, the wrap can be removed.
* After such an update, and after a rebase that touches the port cycle, run `python scripts/check_hcd_wrap.py <firmware.elf>` on an S3 and a P4 build: `hub_root_stop` must call `__wrap_hcd_port_command`. If `hub.c` and `hcd_dwc.c` ever end up in the same object, the wrap stops working without any build error.
* Never add a second `POWER_OFF` after a refusal, and never wait or log inside the wrapper.
* Every power off of the root port goes through `usb_host_lib_set_root_port_power(false)` in `USBHostUPS::cycleRootPort()` (or the function that replaces it), so that the refusal is logged.
