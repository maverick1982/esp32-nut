#include "core/board_settings_store.h"
#include <Preferences.h>
#include "core/app_logger.h"
#include "core/nvs_namespace.h"

static const char* kNamespace = "board";
static const char* kKeyLedOn = "led_on";
static const char* kKeyLedLevel = "led_level";
static const char* kKeyUsbPort = "usb_port";
static const char* kKeyAutoShutdown = "auto_sd";      // US-114
static const char* kKeyQxProtocol = "qx_proto";       // US-138
static const char* kKeyQxNovendor = "qx_novendor";    // US-138
static const char* kKeyQxOnePack = "qx_onepack";      // US-153
static const char* kKeyLedPin = "led_pin";            // US-180

BoardSettings BoardSettingsStore::load(const BoardConfig& board) {
    BoardSettings s = defaultsFor(board);
    Preferences prefs;
    // Read-only: begin() fails while the namespace does not exist, i.e. nothing saved yet
    if (!NvsNamespace::beginRead(prefs, kNamespace)) return s;
    s.led_on = prefs.getBool(kKeyLedOn, s.led_on);
    s.led_level = prefs.getUChar(kKeyLedLevel, s.led_level);
    s.usb_port = prefs.getUChar(kKeyUsbPort, s.usb_port);
    s.auto_shutdown = prefs.getBool(kKeyAutoShutdown, s.auto_shutdown);
    String proto = prefs.getString(kKeyQxProtocol, "");
    snprintf(s.qx_protocol, sizeof(s.qx_protocol), "%s", proto.c_str());
    s.qx_novendor = prefs.getBool(kKeyQxNovendor, s.qx_novendor);
    s.qx_one_pack = prefs.getBool(kKeyQxOnePack, s.qx_one_pack);
    s.led_pin = prefs.getChar(kKeyLedPin, s.led_pin);
    prefs.end();
    const int8_t saved_led_pin = s.led_pin;
    s = sanitize(board, s);
    if (s.led_pin != saved_led_pin) {
        AppLogger::log("WARN", "[BOARD] Saved status LED pin GPIO %d is not valid: using the default GPIO %d",
                       (int)saved_led_pin, (int)s.led_pin);
    }
    return s;
}

bool BoardSettingsStore::save(const BoardSettings& settings) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return false;
    bool ok = prefs.putBool(kKeyLedOn, settings.led_on) > 0 &&
              prefs.putUChar(kKeyLedLevel, settings.led_level) > 0 &&
              prefs.putUChar(kKeyUsbPort, settings.usb_port) > 0 &&
              prefs.putBool(kKeyAutoShutdown, settings.auto_shutdown) > 0 &&
              // putString() returns the length written: 0 for "" (automatic) also on success
              (prefs.putString(kKeyQxProtocol, settings.qx_protocol) > 0 || settings.qx_protocol[0] == '\0') &&
              prefs.putBool(kKeyQxNovendor, settings.qx_novendor) > 0 &&
              prefs.putBool(kKeyQxOnePack, settings.qx_one_pack) > 0 &&
              prefs.putChar(kKeyLedPin, settings.led_pin) > 0;
    prefs.end();
    return ok;
}
