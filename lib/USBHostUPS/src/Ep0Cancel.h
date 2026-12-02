#ifndef EP0_CANCEL_H
#define EP0_CANCEL_H

#include <stdint.h>
#include "usb/usb_host.h"

/**
 * @brief Cancel a stuck control transfer on EP0 without detaching the device (US-157,
 *        issues #78 and #120, ADR 0008).
 *
 * The only place of the firmware that reaches into the internals of the ESP-IDF 5.5 USB
 * Host stack: the public API refuses EP0. ESP32 targets only.
 */
enum class Ep0CancelResult : uint8_t {
    OK,          // EP0 halted, flushed (the URB comes back CANCELED) and cleared
    UNAVAILABLE, // the runtime checks on the USBH internals failed: nothing was touched
    FAILED,      // a pipe command failed (why = its esp_err_t name)
};

// Runtime checks only, nothing is touched: device_t layout, pipe pointer and pipe context.
// epIn is an endpoint of an interface claimed on dev (the HID interrupt IN).
bool ep0CancelAvailable(usb_device_handle_t dev, uint8_t epIn, const char** why);

// The checks, then HALT, FLUSH and CLEAR of the EP0 default pipe. Call it only when no
// control request of ours is running (USBHostUPS: under _op_mutex).
Ep0CancelResult ep0Cancel(usb_device_handle_t dev, uint8_t epIn, const char** why);

#endif // EP0_CANCEL_H
