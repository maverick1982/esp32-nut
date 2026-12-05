#ifndef EP0_PIPE_LOCATOR_H
#define EP0_PIPE_LOCATOR_H

#include <stdint.h>
#include <stddef.h>

/**
 * @brief Find the EP0 default pipe inside the private device_t of the ESP-IDF 5.5 USBH
 *        (US-157, issues #78 and #120, ADR 0008).
 *
 * Pure logic, so it runs in the native unit tests; the pipe is never dereferenced here
 * (Ep0Cancel.cpp does it, after its own checks).
 *
 * The public USB Host API refuses EP0 (check_ep_addr, usbh.c:197) and device_t has no
 * getter for its default pipe. Idf55DeviceLayout mirrors struct device_s of ESP-IDF 5.5.5
 * (components/usb/usbh.c:50-95) up to constant.default_pipe:
 * - dynamic: tailq_entry (2 pointers), flags (uint32_t union), action_flags,
 *   num_ctrl_xfers_inflight, state (usb_device_state_t, an int-sized enum), open_count;
 * - mux_protected.endpoints[NUM_NON_DEFAULT_EP], with NUM_NON_DEFAULT_EP =
 *   (EP_NUM_MAX - 1) * 2 = 30 (usbh.c:23-25);
 * - constant.default_pipe, the first constant member.
 *
 * The mirror is trusted only after a check against the real thing: the endpoint handle
 * given by usbh_ep_get_handle() for a known endpoint address must sit at the index that
 * get_ep_from_addr() (usbh.c:210-222) would use. OUT endpoints come first: number - 1
 * for OUT, number - 1 + (EP_NUM_MAX - EP_NUM_MIN) = number + 14 for IN.
 */
struct Idf55DeviceLayout {
    // dynamic
    void* tqe_next;
    void** tqe_prev;
    uint32_t flags;
    uint32_t action_flags;
    int num_ctrl_xfers_inflight;
    int state;
    uint32_t open_count;
    // mux_protected
    void* endpoints[30];
    // constant
    void* default_pipe;
};

// ESP32 targets (32-bit pointers): the offsets of device_s in usbh.c of ESP-IDF 5.5.5. On the
// 64-bit native build the offsets differ and only the logic is tested.
static_assert(sizeof(void*) != 4 || offsetof(Idf55DeviceLayout, endpoints) == 28,
              "device_t layout: endpoints moved");
static_assert(sizeof(void*) != 4 || offsetof(Idf55DeviceLayout, default_pipe) == 148,
              "device_t layout: default_pipe moved");

// Index of a non-default endpoint in device_t::endpoints, -1 when the address is EP0 or
// out of range
static inline int ep0EndpointIndex(uint8_t epAddr) {
    const int num = epAddr & 0x0F;
    if (num < 1 || num > 15) return -1;
    int index = num - 1;
    if (epAddr & 0x80) index += 15;
    return index;
}

// The default pipe of dev, or nullptr when the endpoint handle of epAddr is not where the
// mirrored layout expects it (layout mismatch, wrong device or bad arguments)
static inline void* ep0LocateDefaultPipe(const void* dev, const void* epHdl, uint8_t epAddr) {
    if (dev == nullptr || epHdl == nullptr) return nullptr;
    const int index = ep0EndpointIndex(epAddr);
    if (index < 0) return nullptr;
    const Idf55DeviceLayout* d = static_cast<const Idf55DeviceLayout*>(dev);
    if (d->endpoints[index] != epHdl) return nullptr;
    return d->default_pipe;
}

#endif // EP0_PIPE_LOCATOR_H
