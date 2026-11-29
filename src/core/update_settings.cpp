#include "core/update_settings.h"
#include <Preferences.h>
#include "core/nvs_namespace.h"

static const char* kNamespace = "update";
static const char* kKeyAuto = "auto";

void UpdateSettings::begin() {
    _auto = true;
    Preferences prefs;
    // Read-only: begin() fails while the namespace does not exist, i.e. nothing saved yet
    if (!NvsNamespace::beginRead(prefs, kNamespace)) return;
    _auto = prefs.getBool(kKeyAuto, true);
    prefs.end();
}

bool UpdateSettings::setAutoCheck(bool enabled) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return false;
    bool ok = prefs.putBool(kKeyAuto, enabled) > 0;
    prefs.end();
    if (ok) _auto = enabled;
    return ok;
}
