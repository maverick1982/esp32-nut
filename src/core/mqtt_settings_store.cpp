#include "core/mqtt_settings_store.h"
#include <Preferences.h>
#include "core/nvs_namespace.h"

static const char* kNamespace = "mqtt";
static const char* kKeyHost = "host";
static const char* kKeyPort = "port";
static const char* kKeyUser = "user";
static const char* kKeyPass = "pass";
static const char* kKeyBase = "base";
static const char* kKeyStateOn = "st_on";
static const char* kKeyStateInterval = "st_int";
static const char* kKeyDiscoveryOn = "ha_on";
static const char* kKeyDiscoveryPrefix = "ha_pfx";

MqttSettings MqttSettingsStore::load(const String& default_base) {
    MqttSettings s = mqttDefaults(default_base);
    Preferences prefs;
    // Read-only: begin() fails while the namespace does not exist, i.e. nothing saved yet
    if (!NvsNamespace::beginRead(prefs, kNamespace)) return s;
    s.host = prefs.getString(kKeyHost, s.host);
    s.port = prefs.getUShort(kKeyPort, s.port);
    s.username = prefs.getString(kKeyUser, s.username);
    s.password = prefs.getString(kKeyPass, s.password);
    // Absent for the default base topic: getString() would log an error for a missing key
    if (prefs.isKey(kKeyBase)) s.base_topic = prefs.getString(kKeyBase, s.base_topic);
    prefs.end();
    return sanitize(s, default_base);
}

// putString() returns 0 for an empty string: the stored value is read back instead
static bool putChecked(Preferences& prefs, const char* key, const String& value) {
    prefs.putString(key, value);
    return prefs.getString(key, "") == value;
}

bool MqttSettingsStore::save(const MqttSettings& s, const String& default_base) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return false;
    bool ok = putChecked(prefs, kKeyHost, s.host) &&
              prefs.putUShort(kKeyPort, s.port) > 0 &&
              putChecked(prefs, kKeyUser, s.username) &&
              putChecked(prefs, kKeyPass, s.password);
    // The default is not stored: it follows the device id
    const String base = storedBaseTopic(s.base_topic, default_base);
    if (ok && base.length() > 0) {
        ok = putChecked(prefs, kKeyBase, base);
    } else if (ok && prefs.isKey(kKeyBase)) {
        ok = prefs.remove(kKeyBase);
    }
    prefs.end();
    return ok;
}

MqttStateSettings MqttSettingsStore::loadState() {
    MqttStateSettings s = mqttStateDefaults();
    Preferences prefs;
    if (!NvsNamespace::beginRead(prefs, kNamespace)) return s;
    // isKey() first: a missing key would log an error
    if (prefs.isKey(kKeyStateOn)) s.enabled = prefs.getBool(kKeyStateOn, s.enabled);
    if (prefs.isKey(kKeyStateInterval)) s.interval_s = prefs.getUShort(kKeyStateInterval, s.interval_s);
    prefs.end();
    return sanitize(s);
}

bool MqttSettingsStore::saveState(const MqttStateSettings& s) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return false;
    // putBool() returns 1 byte written, also for false
    const bool ok = prefs.putBool(kKeyStateOn, s.enabled) > 0 && prefs.putUShort(kKeyStateInterval, s.interval_s) > 0;
    prefs.end();
    return ok;
}

MqttDiscoverySettings MqttSettingsStore::loadDiscovery() {
    MqttDiscoverySettings s = mqttDiscoveryDefaults();
    Preferences prefs;
    if (!NvsNamespace::beginRead(prefs, kNamespace)) return s;
    // isKey() first: a missing key would log an error
    if (prefs.isKey(kKeyDiscoveryOn)) s.enabled = prefs.getBool(kKeyDiscoveryOn, s.enabled);
    if (prefs.isKey(kKeyDiscoveryPrefix)) s.prefix = prefs.getString(kKeyDiscoveryPrefix, s.prefix);
    prefs.end();
    return sanitize(s);
}

bool MqttSettingsStore::saveDiscovery(const MqttDiscoverySettings& s) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return false;
    // putBool() returns 1 byte written, also for false
    const bool ok = prefs.putBool(kKeyDiscoveryOn, s.enabled) > 0 && putChecked(prefs, kKeyDiscoveryPrefix, s.prefix);
    prefs.end();
    return ok;
}
