/*
 * esp32-nut
 * SPDX-License-Identifier: Apache-2.0
 *
 * [esp32-nut, issue 188] Lengths of the control transfers of hid_host.c, pure and tested
 * on the host (test_hid_ctrl_xfer).
 *
 * The HCD programs the data stage with num_bytes - 8. When a device answers a control IN
 * request with more bytes than that, ESP-IDF 5.5 does not report an overflow: the residual
 * count wraps and _buffer_parse_ctrl() asserts (hcd_dwc.c:2388), rebooting the board.
 * ESP-IDF rounds the data stage of its own IN requests up to bMaxPacketSize0
 * (usb_host.c, usb_round_up_to_mps) and keeps wLength in the setup packet: the device sees
 * the same request, and an answer longer than wLength by less than one packet lands in the
 * buffer, where it is truncated. OUT data stages stay exact, as ESP-IDF requires.
 */

#ifndef HID_CTRL_XFER_H
#define HID_CTRL_XFER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HID_CTRL_SETUP_SIZE 8u

/**
 * @brief num_bytes of a control transfer: setup packet plus data stage.
 *
 * @param data_in  true for a request with an IN data stage
 * @param wLength  wLength of the setup packet, never changed by the rounding
 * @param mps      bMaxPacketSize0 of the device, 0 when unknown (exact length)
 */
static inline size_t hid_ctrl_xfer_size(bool data_in, uint16_t wLength, uint8_t mps)
{
    size_t data = wLength;
    if (data_in && mps > 0) {
        data = ((data + mps - 1) / mps) * mps;
    }
    return HID_CTRL_SETUP_SIZE + data;
}

/**
 * @brief Bytes of an IN response handed to the caller: at most wLength, never the setup
 * packet nor bytes past the response.
 *
 * @param actual_num_bytes  actual_num_bytes of the transfer, setup packet included
 * @param wLength           wLength of the request
 */
static inline size_t hid_ctrl_in_payload_len(size_t actual_num_bytes, uint16_t wLength)
{
    if (actual_num_bytes < HID_CTRL_SETUP_SIZE) {
        return 0;
    }
    size_t response = actual_num_bytes - HID_CTRL_SETUP_SIZE;
    return response < wLength ? response : wLength;
}

#ifdef __cplusplus
}
#endif

#endif // HID_CTRL_XFER_H
