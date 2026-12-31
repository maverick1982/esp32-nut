#ifndef CH340_UART_SETUP_H
#define CH340_UART_SETUP_H

#include "ISerialPort.h"

// WCH CH340 (1a86:7523), USB vendor requests for the Q* serial line.
// Register reference: Espressif esp-usb usb_host_ch34x_vcp 2.2.1.
// Revision differences: Linux ch341, ch341_set_baudrate_lcr().
namespace Ch340Uart {

// The write callback sends one zero-length vendor OUT request on EP0.
// Keep the device out of protocol probing after any failed transfer.
template<class Write>
bool configure(const SerialLineSettings& s, uint8_t version, Write& write) {
    if (s.baud != 2400 || s.data_bits != 8 || s.parity != 'N' || s.stop_bits != 1) return false;
    if (!write(0xA1, 0, 0)) return false; // serial init

    // Prescaler 1: 93750 / 39 = 2403.85 baud. Bit 7 enables short packets
    // on newer chips and has the opposite effect on some old revisions.
    const uint16_t baud = ((256 - 39) << 8) | 1 | (version > 0x27 ? 0x80 : 0);
    if (!write(0x9A, 0x1312, baud)) return false;
    // Older chips default to 8N1 and do not have the combined LCR.
    if (version >= 0x30 && !write(0x9A, 0x2518, 0x00C3)) return false; // RX, TX, 8N1
    const uint16_t lines = (s.dtr ? 0 : 0x20) | (s.rts ? 0 : 0x40); // active low
    return write(0xA4, lines, 0);
}

} // namespace Ch340Uart

#endif // CH340_UART_SETUP_H
