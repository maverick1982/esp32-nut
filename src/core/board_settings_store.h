#ifndef CORE_BOARD_SETTINGS_STORE_H
#define CORE_BOARD_SETTINGS_STORE_H

#include "board/board_settings.h"

/**
 * Board settings of the web UI (US-094), kept in the NVS namespace "board": led_on,
 * led_level, usb_port, auto_sd (US-114), qx_proto and qx_novendor (US-138, string "" =
 * automatic and bool), qx_onepack (US-153, bool), led_pin (US-180). load() gives the profile
 * defaults for missing keys and sanitizes the stored values (PDR 0002 D4), with a WARN log
 * line for a discarded LED pin.
 */
class BoardSettingsStore {
public:
    BoardSettings load(const BoardConfig& board);
    bool save(const BoardSettings& settings);
};

#endif // CORE_BOARD_SETTINGS_STORE_H
