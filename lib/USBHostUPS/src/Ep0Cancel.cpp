#include "Ep0Cancel.h"

#include "esp_err.h"
#include "esp_idf_version.h"
#include "esp_memory_utils.h"
#include "Ep0PipeLocator.h"

/*
 * US-157 (issues #78 and #120, ADR 0008): cancel a stuck control transfer on EP0.
 *
 * The HCD has no transfer timeout and usb_host_endpoint_halt/flush/clear() refuse EP0
 * (check_ep_addr, usbh.c:197), so a GET_REPORT the UPS never answers stays in flight until
 * the device goes away. The USBH frees it on DEV_GONE with HALT, FLUSH and, when the device
 * is still there, CLEAR of the default pipe (handle_ep0_flush/handle_ep0_clear,
 * usbh.c:537-570). This file runs the same three commands without the device going away:
 * - HALT stops the channel while the port is enabled (_pipe_cmd_halt, hcd_dwc.c:1771);
 * - FLUSH hands the URB back as USB_TRANSFER_STATUS_CANCELED and calls ep0_pipe_callback
 *   (_pipe_cmd_flush, hcd_dwc.c:1798); the USBH dequeues it in usbh_process() and the HID
 *   driver gets it in ctrl_xfer_done(), which clears ctrl_inflight;
 * - CLEAR makes the pipe active again (_pipe_cmd_clear, hcd_dwc.c:1846).
 * hcd_urb_dequeue() (hcd_dwc.c:2650) does not look at the pipe state, so the dequeue of the
 * USBH can run after the CLEAR.
 *
 * device_t is private and has no getter for its default pipe: Ep0PipeLocator.h mirrors its
 * layout, and the pipe is used only after these checks:
 * 1. usbh_ep_get_handle() finds the claimed endpoint epIn;
 * 2. that handle sits where the mirrored layout puts it (else: layout mismatch);
 * 3. the pipe pointer is in RAM, where the HCD allocates it (calloc, hcd_dwc.c:1905);
 * 4. hcd_pipe_get_context() of the pipe is the device itself (device_alloc, usbh.c:366-380).
 * The pipe is not dereferenced before check 4, which is the first call that reads it.
 */

#if !(ESP_IDF_VERSION_MAJOR == 5 && ESP_IDF_VERSION_MINOR == 5)
#error "Ep0Cancel relies on the device_t layout of ESP-IDF 5.5 (US-157, ADR 0008): check usbh.c and Ep0PipeLocator.h"
#endif

extern "C" {
// components/usb/private_include/usbh.h:622 and hcd.h:443, 482 (exported by libusb.a)
esp_err_t usbh_ep_get_handle(usb_device_handle_t dev_hdl, uint8_t bEndpointAddress, void** ep_hdl_ret);
void* hcd_pipe_get_context(void* pipe_hdl);
esp_err_t hcd_pipe_command(void* pipe_hdl, int command);
}

namespace {
// hcd_pipe_cmd_t, components/usb/private_include/hcd.h:109-111
const int HCD_PIPE_CMD_HALT = 0;
const int HCD_PIPE_CMD_FLUSH = 1;
const int HCD_PIPE_CMD_CLEAR = 2;

void* locatePipe(usb_device_handle_t dev, uint8_t epIn, const char** why) {
    void* ep = nullptr;
    if (dev == nullptr || usbh_ep_get_handle(dev, epIn, &ep) != ESP_OK || ep == nullptr) {
        *why = "endpoint handle not found";
        return nullptr;
    }
    void* pipe = ep0LocateDefaultPipe(dev, ep, epIn);
    if (pipe == nullptr) {
        *why = "device layout mismatch";
        return nullptr;
    }
    // calloc() of the HCD: internal RAM, or PSRAM when internal RAM runs out
    // (CONFIG_SPIRAM_USE_MALLOC of the Arduino libs)
    if (!esp_ptr_internal(pipe) && !esp_ptr_external_ram(pipe)) {
        *why = "pipe pointer outside RAM";
        return nullptr;
    }
    if (hcd_pipe_get_context(pipe) != (void*)dev) {
        *why = "pipe context mismatch";
        return nullptr;
    }
    return pipe;
}
} // namespace

bool ep0CancelAvailable(usb_device_handle_t dev, uint8_t epIn, const char** why) {
    const char* dummy = nullptr;
    if (why == nullptr) why = &dummy;
    *why = "";
    return locatePipe(dev, epIn, why) != nullptr;
}

Ep0CancelResult ep0Cancel(usb_device_handle_t dev, uint8_t epIn, const char** why) {
    const char* dummy = nullptr;
    if (why == nullptr) why = &dummy;
    *why = "";
    void* pipe = locatePipe(dev, epIn, why);
    if (pipe == nullptr) return Ep0CancelResult::UNAVAILABLE;
    static const int cmds[] = {HCD_PIPE_CMD_HALT, HCD_PIPE_CMD_FLUSH, HCD_PIPE_CMD_CLEAR};
    for (int cmd : cmds) {
        // CLEAR fails only if the device went away meanwhile: FAILED, the port cycle follows
        const esp_err_t err = hcd_pipe_command(pipe, cmd);
        if (err != ESP_OK) {
            *why = esp_err_to_name(err);
            return Ep0CancelResult::FAILED;
        }
    }
    return Ep0CancelResult::OK;
}
