---
type: decision
title: "Accurate HID Report Length Tracking and Memory Optimization"
description: "Documento ADR: Accurate HID Report Length Tracking and Memory Optimization"
tags: [adr, decision, hid, usb, memory, issue-195]
---
# Accurate HID Report Length Tracking and Memory Optimization

* **ADR ID:** 0007
* **Status:** Accepted
* **Date:** 2026-09-19
* **Authors:** @maverick1982, Antigravity

## Context and Problem Statement
In earlier iterations (ADR 0005), we attempted to resolve USB STALLs and WDT freezes by dynamically calculating GET_REPORT sizes and introducing custom Quirks (like `QUIRK_MAX_REPORT_SIZE_1`). However, this approach failed to properly calculate the exact expected lengths for UPS devices with extensive padding in their HID descriptors. It led to regressions where devices like CyberPower failed to respond (`0x108 Invalid Response` or timeouts) when the requested length exceeded their internal strict payload limits, or when devices like APC returned padded buffers that mismatched the expected sizes.
Additionally, the dynamic tracking logic relied on C++ `String` objects for HID mapping paths, causing severe heap fragmentation across long-running polling loops.

How can we robustly calculate the exact expected byte length for any HID report across all vendors, gracefully handle vendor-specific padded responses, and eliminate memory fragmentation?

## Considered Options
* **Option 1: Continue Hardcoding Lengths and Quirks per Vendor**
  Maintain lists of expected lengths or specific quirks for every single UPS model.
* **Option 2: Faithful "NUT Way" Length Tracking with Truncation Tolerance**
  Emulate the upstream C++ NUT source code by precisely accumulating the bit lengths (including padding bits) during the initial HID descriptor parsing. Store these exact expected sizes mapped by Report ID and Report Type. Furthermore, tolerate padding discrepancies by configuring the underlying ESP-IDF `hid_host.c` to gracefully truncate responses that exceed the requested length, rather than failing the transfer entirely. Replace all `String` usage with fixed `char path[80]` arrays to solve fragmentation.

## Decision Outcome
Chosen option: "**Option 2: Faithful "NUT Way" Length Tracking with Truncation Tolerance**", because it guarantees universal compatibility by adhering exactly to the hardware's declared specifications rather than guessing or hardcoding sizes. It eliminates the need for arbitrary vendor quirks, provides a stable fix for `0x108` and timeout errors, and ensures long-term system stability by completely eradicating heap fragmentation.

## Consequences
### Positive
* Universal compatibility with strict (e.g. CyberPower) and padded (e.g. APC) UPS firmwares.
* Complete elimination of heap fragmentation in the `HIDParser` and drivers.
* Obsoletes manual quirks (e.g., `QUIRK_MAX_REPORT_SIZE_1`), reducing maintenance overhead.
* Significant reduction in TIMEOUT and Invalid Response errors during polling.

### Negative
* The codebase requires modifying the upstream ESP-IDF component `hid_host.c` to handle truncation, making future ESP-IDF updates slightly more complex.
* Transitioning from `String` to `const char*` and fixed arrays requires stricter memory management and string manipulation (e.g., `strcmp`, `strncat`).

## Impact on Agent Implementation
* Agents MUST NEVER use hardcoded report lengths (like `64`) when calling `requestReport`. They MUST ALWAYS use `host->getHIDParser()->getExpectedLength(report_id, report_type)`. `GenericDriver` does it for every `PollItem` with `length` 0. Known exception: the fixed Powercom lists (8 bytes, inherited from the previous driver), to be revisited when the `feature/issue-36` Powercom work is ported.
* Agents MUST NEVER use `String` objects for HID paths (`HIDUsageDef.path`) or map keys. Use `char[80]` arrays or `const char*` with proper custom comparators for `std::map`. (The active beeper path is still kept as a `String` in `GenericDriver` and `USBHostUPS`.)
* INPUT reports longer than one packet are rebuilt by `InputReassembler` from `HIDParser::getInputLength()` (ADR 0008, review A4).
* Agents MUST assume that padding bits are part of the report length calculation, maintaining the "NUT Way" exact bit counting algorithm.
* This ADR effectively supersedes ADR 0005 regarding report length handling and quirks.
* Control requests with an IN data stage in `hid_host.c` size their transfer with `hid_ctrl_xfer_size()` (`lib/usb_host_hid/hid_ctrl_xfer.h`) and copy the response with `hid_ctrl_in_copy_response()`; requests with an OUT data stage or none keep `8 + wLength` (see the US-161 addendum).

### Addendum: control IN buffers rounded up to bMaxPacketSize0 (US-161, issue #188, 2026-12-05)

* **Problem.** The truncation of answers longer than `wLength` in `hid_control_transfer()` could never run. The HCD programs the data stage with `num_bytes - 8`, and `hid_host.c` used `num_bytes = 8 + wLength`. When a device sends more than that, ESP-IDF 5.5.5 does not report an overflow: the residual count of the DMA descriptor exceeds the programmed length and `_buffer_parse_ctrl()` asserts (`hcd_dwc.c:2388`, `rem_len <= (transfer->num_bytes - sizeof(usb_setup_packet_t))`), which reboots the board. Issue #188 shows this assert in a boot loop with an APC Back-UPS CS 500 (FW 808.q10) on an ESP32-S3. The Liebert 10af:0002 failed the same way (report 30, declared 2 bytes, answered with 3; `QUIRK_MIN_REQUEST_8`, issue #160).
* **Rule.** ESP-IDF rounds the data stage of its own IN requests up to `bMaxPacketSize0` (`usb_host.c`, `usb_round_up_to_mps`). `hid_host.c` now does the same for every request with an IN data stage (GET_DESCRIPTOR, GET_REPORT, GET_IDLE, GET_PROTOCOL): `num_bytes = 8 + wLength` rounded up to the multiple of `bMaxPacketSize0`, read from the device descriptor when the device is installed. `wLength` in the setup packet is unchanged, so the device sees the same request (no risk for the strict CyberPower firmwares). Requests with an OUT data stage or no data stage keep exactly `8 + wLength`, as ESP-IDF requires. Without `bMaxPacketSize0` the exact lengths are kept.
* **Truncation.** An answer longer than `wLength`, within the rounded buffer, reaches the caller truncated to `wLength`, with a DEBUG line. The caller never receives more than `wLength` bytes nor bytes past the answer. Before US-161 such an answer was refused with `ESP_ERR_INVALID_SIZE` (in practice it never got that far).
* **Buffer.** When the control buffer is smaller than the rounded size, `hid_device_ensure_ctrl_size()` reallocates it after `hid_device_lock_ctrl()`, so never while a transfer is in flight (ADR 0008). If the reallocation fails, the request fails with `ESP_ERR_NO_MEM` and is not submitted.
* **Limit.** The rounding covers answers that exceed `wLength` by less than one packet. Longer excesses still need a per-model length: `IHidDriver::requestLength()` or `QUIRK_MIN_REQUEST_8`.
* **APC.** `APCDriver::requestLength()` replicates `general_apc_check()` of `apc-hid.c`: for products starting with `Back-UPS ES 525` or `Back-UPS CS`, every GET_REPORT asks `MAX_REPORT_ALLOC` (256) bytes, as `libhid.c` does. NUT reports that the Back-UPS CS 650 overflows on report 0x46 (`ConfigVoltage`, which the #188 descriptor declares 2 bytes long with the ID). That this report causes the #188 crash is a hypothesis: only a test firmware on the reporter's UPS can confirm it.

### Addendum: report descriptor length of EcoFlow 3746:ffff (US-166, issue #195, 2026-12-09)

* **Problem.** Both USB Diagnostics exports of an EcoFlow River 3 Plus (3746:ffff, issue #195) carry the same report descriptor of 376 bytes, which stops in the middle of report 7: a usage without its main item and collections left open. `hid_host.c` requested the report descriptor only with `wReportDescriptorLength` of the HID descriptor found in the configuration descriptor.
* **Upstream.** NUT `libusb1.c` reads two lengths: the HID descriptor requested with GET_DESCRIPTOR (type 0x21, 9 bytes, method 1) and the one in the configuration descriptor (method 2). It requests method 2 first and method 1 as the fallback. Since `09240dc` (2026-08-13), for 3746:ffff with two different lengths it requests the longer one first, because it "makes the complete descriptor available on affected River 3 Plus firmware".
* **Rule.** `ReportDescLength` (pure, native tests, ADR 0010) gives the lengths to request in order, as `rdlens[]` of `libusb1.c`. Method 1 is read only for 3746:ffff (exact PID). Every other device requests `wReportDescriptorLength` alone, with the same single request as before. A length of 0 or over `HID_MAX_REPORT_DESC_LEN` (2048; 6144 since US-172) is skipped. An answer shorter than the requested length is accepted with the bytes received, as before (review C3). The Eaton v2.02 branch of `libusb1.c` is not ported.
* **Stack deviations** (marked `[esp32-nut, issue 195]`): `hid_host_get_hid_descriptor_report_length()` (method 1, through the control pipe lock of ADR 0008, during the claim, before the IN transfer starts), `hid_host_get_report_descriptor_size()` (method 2), and `hid_host_get_report_descriptor_with_length()`. `hid_host_get_report_descriptor()` is that call with `wReportDescriptorLength`.
* **Diagnostics.** For 3746:ffff the DEBUG log and the USB Diagnostics export (`report_descriptor_lengths`: `hid_descriptor`, `config_descriptor`, `requested`, `received`; -1 for a method that failed) carry the lengths. The exports of other devices are unchanged byte for byte.
* **Risk.** A timeout of the method 1 request keeps EP0 busy, so the report descriptor request is refused and the claim takes the existing path of a missing descriptor (retries of issue #97, then the restart of ADR 0008). Only 3746:ffff sends that request.
* **Hypothesis.** That 376 is `wReportDescriptorLength` and that method 1 gives the complete length on the reporter's unit is not verified: the export of the test firmware will show it.

### Addendum: report descriptor limit of 6144 bytes (US-172, discussion #212, 2026-12-12)

* **Problem.** The Eaton 5PX (0463:ffff, discussion #212) declares a report descriptor of 2580 bytes. With the limit of 2048 bytes inherited from the ESP-IDF HID driver, the length was skipped, the interface was dropped after the retries and NUT answered `ERR DATA-STALE`.
* **Rule.** The limit is 6144 bytes, `MAX_REPORT_SIZE` (0x1800) of `libusb1.c`, which skips a longer length the same way. It holds in `HID_MAX_REPORT_DESC_LEN` of `hid_host.c` and in `ReportDescLength::MAX_LENGTH`, which keep the same value. The descriptor buffer is still allocated at the length the device declares: devices with shorter descriptors use no extra memory.
* **Stack deviation** (marked `[esp32-nut, discussion 212]`): the value of `HID_MAX_REPORT_DESC_LEN` only.
