#ifndef USB_DIAG_MASK_H
#define USB_DIAG_MASK_H

#include "UsbDiagSnapshot.h"

/**
 * @brief Masks the UPS serial number in the data of the USB diagnostics export (US-181), so
 * the file can be attached to a public issue. It works on the snapshot, which is already a
 * copy: the NUT server, the dashboard and MQTT keep the real value.
 *
 * Each character becomes 'X', so lengths do not change:
 * - in serial_number, serial.serial_number and the variables whose last name element
 *   contains "serial" (ups.serial, device.serial, unmapped.*.serialnumber);
 * - wherever the same value appears in the Q* answers, the report data, the manufacturer,
 *   the product and the other variables, when it is long and varied enough to be told from
 *   other data;
 * - in the answer to QID (voltronic), also when it did not become a variable.
 *
 * A value with no letter and no digit but 0 (blank, "000000000") is kept: it tells how the
 * UPS behaves and identifies nobody.
 */
void maskSerialNumbers(UsbDiagSnapshot& s);

#endif // USB_DIAG_MASK_H
