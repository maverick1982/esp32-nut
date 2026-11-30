#ifndef USB_PORT_OWNER_H
#define USB_PORT_OWNER_H

/**
 * @brief Which family serves the one UPS of the board when a hub carries both a HID UPS and
 * a serial device (ADR 0014, section 6).
 *
 * A HID UPS has the port whatever the order of enumeration: the serial family also takes any
 * CDC-ACM device through its class fallback, and that may not be a UPS at all. A serial UPS
 * bound first is released when a HID UPS is claimed, and takes the port again when that HID
 * UPS goes away. Pure logic for USBHostUPS (poll task) and the native tests.
 */
namespace UsbPortOwner {

// A HID UPS is being bound: true when the serial UPS bound before must be released first
inline bool releaseSerialForHid(bool serialBound) {
    return serialBound;
}

struct SerialStep {
    bool release = false; // the serial UPS bound so far goes (its device closed or changed)
    bool attach = false;  // the open serial device gets the Q* driver
};

/**
 * @brief serviceSerialPort(): what to do with the serial UPS on this poll step.
 * @param portChanged the serial port opened or closed since the last step
 * @param hidLeft the bound HID UPS disconnected since the last step
 * @param serialBound a serial UPS is bound
 * @param hidBound a HID UPS is bound
 * @param portReady a serial device is open and can be configured
 */
inline SerialStep serialStep(bool portChanged, bool hidLeft, bool serialBound, bool hidBound, bool portReady) {
    SerialStep s;
    if (portChanged) {
        s.release = serialBound;
        s.attach = portReady && !hidBound;
    } else if (hidLeft) {
        s.attach = portReady && !serialBound && !hidBound;
    }
    return s;
}

} // namespace UsbPortOwner

#endif // USB_PORT_OWNER_H
