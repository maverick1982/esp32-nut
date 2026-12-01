#include "core/led_settings_store.h"
#include <Preferences.h>
#include "core/nvs_namespace.h"

static const char* kNamespace = "led";
static const char* kKeyBlob = "cfg";

LedSettings LedSettingsStore::load() {
    LedSettings s = ledDefaults();
    Preferences prefs;
    // Read-only: begin() fails while the namespace does not exist, i.e. nothing saved yet
    if (!NvsNamespace::beginRead(prefs, kNamespace)) return s;
    uint8_t buf[LED_BLOB_SIZE];
    const size_t stored = prefs.getBytesLength(kKeyBlob);
    if (stored == LED_BLOB_SIZE && prefs.getBytes(kKeyBlob, buf, LED_BLOB_SIZE) == LED_BLOB_SIZE) {
        LedSettings loaded;
        if (ledDeserialize(buf, LED_BLOB_SIZE, loaded)) s = loaded;
    }
    prefs.end();
    return s;
}

bool LedSettingsStore::save(const LedSettings& settings) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return false;
    uint8_t buf[LED_BLOB_SIZE];
    const size_t n = ledSerialize(ledSanitize(settings), buf);
    const bool ok = prefs.putBytes(kKeyBlob, buf, n) == n;
    prefs.end();
    return ok;
}
