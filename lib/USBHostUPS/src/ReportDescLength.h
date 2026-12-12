#ifndef REPORT_DESC_LENGTH_H
#define REPORT_DESC_LENGTH_H

#include <stdint.h>

/**
 * @brief Lengths of the report descriptor to request, in order (issue #195).
 *
 * Pure logic, so it runs in the native unit tests. Mirrors rdlens[] of
 * nut_repo/drivers/libusb1.c since 09240dc. Method 1 is the HID descriptor read with
 * GET_DESCRIPTOR (type 0x21), method 2 is wReportDescriptorLength of the configuration
 * descriptor. Some River 3 Plus firmware declare two different lengths, and only the longer
 * one gives the complete descriptor: for 3746:ffff the longer goes first, the shorter is
 * the fallback when its request fails. Elsewhere method 2 goes first.
 *
 * Differences from libusb1.c:
 * - a length of 0 is skipped: hid_host.c rejects an empty answer anyway;
 * - the Eaton v2.02 branch (0x463, bcdDevice 0x0202) is not ported.
 * A length over MAX_LENGTH is skipped, as NUT skips one over sizeof(rdbuf).
 */
namespace ReportDescLength {

// MAX_REPORT_SIZE of nut_repo/drivers/libusb1.c (discussion #212); same value as
// HID_MAX_REPORT_DESC_LEN of hid_host.c
static const uint16_t MAX_LENGTH = 6144;

struct Attempts {
    uint8_t count = 0;
    uint16_t len[2] = {0, 0};
};

// Method 1 is read only for 3746:ffff. Exact PID, as libusb1.c: in UPS_QUIRKS a PID of
// 0xFFFF means any PID, and would take every EcoFlow device.
inline bool readsHidDescriptor(uint16_t vid, uint16_t pid) {
    return vid == 0x3746 && pid == 0xFFFF;
}

// hidLen: method 1, cfgLen: method 2; -1 when failed or not read
inline Attempts order(uint16_t vid, uint16_t pid, int32_t hidLen, int32_t cfgLen) {
    int32_t candidates[2];
    if (readsHidDescriptor(vid, pid) && hidLen != cfgLen) {
        candidates[0] = hidLen > cfgLen ? hidLen : cfgLen;
        candidates[1] = hidLen > cfgLen ? cfgLen : hidLen;
    } else {
        candidates[0] = cfgLen >= 0 ? cfgLen : hidLen;
        candidates[1] = cfgLen >= 0 ? hidLen : cfgLen;
    }
    if (hidLen == cfgLen) candidates[1] = -1;

    Attempts a;
    for (int32_t len : candidates) {
        if (len > 0 && len <= MAX_LENGTH) a.len[a.count++] = (uint16_t)len;
    }
    return a;
}

}  // namespace ReportDescLength

// The lengths of the last report descriptor read, for the log and the USB Diagnostics export
struct ReportDescLengths {
    bool hidDescriptorRead = false;  // method 1 attempted (3746:ffff only)
    int32_t hidDescriptor = -1;      // method 1, -1 when failed or not read
    int32_t configDescriptor = -1;   // method 2, wReportDescriptorLength
    uint16_t requested = 0;          // wLength of the request that succeeded
    uint16_t received = 0;           // bytes received, can be fewer than requested
};

#endif // REPORT_DESC_LENGTH_H
