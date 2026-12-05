#ifndef I_QX_HOST_PORT_H
#define I_QX_HOST_PORT_H

#include "QxTypes.h"

/**
 * @brief The host as the Q* driver sees it (US-136): the lock of the UPS data it shares with
 * the readers (the recursive _mutex, ADR 0008) and the System Log.
 *
 * The driver takes the lock only to publish its data and its diagnostics, never around a Q*
 * command.
 */
class IQxHostPort {
public:
    virtual ~IQxHostPort() = default;
    virtual void lock() const = 0;
    virtual void unlock() const = 0;
    // level as USBHostUPS::log() ("INFO", "WARN", "ERROR"), text without trailing newline
    virtual void log(const char* level, const char* text) const = 0;
    // True during the link back-off (USBHostUPS::isPollingPaused()): the driver skips its
    // step, as the HID drivers do, instead of counting refused transfers as failed attempts
    virtual bool pollingPaused() const { return false; }
    // Result of every Q* command of the transport (qx_command() of NUT, US-141): >= 0 ends a
    // streak of QX_USB_ERR_DESYNC, which asks the host to reset the device (QxDesyncPolicy)
    virtual void transportResult(int ret) { (void)ret; }
    // battery.packs and battery.voltage.{nominal,low,high} of the custom variables of NUT
    // Server (override.* of ups.conf, US-153): 0 when not set or not valid. Read at every
    // claim of a protocol, so a change counts from the next connection of the driver
    virtual QxBatteryOverrides customBattery() const { return QxBatteryOverrides(); }
};

#endif // I_QX_HOST_PORT_H
