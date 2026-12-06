#include "core/static_ip_store.h"
#include <Preferences.h>
#include "core/nvs_namespace.h"
#include "core/app_logger.h"

static const char* kNamespace = "net";
static const char* kKeyEnabled = "sip_on";
static const char* kKeyIp = "sip_ip";
static const char* kKeyMask = "sip_mask";
static const char* kKeyGateway = "sip_gw";
static const char* kKeyDns1 = "sip_dns1";
static const char* kKeyDns2 = "sip_dns2";

StaticIpConfig StaticIpStore::load() {
    StaticIpConfig c;
    Preferences prefs;
    // Read-only: begin() fails while the namespace does not exist, i.e. nothing saved yet
    if (!NvsNamespace::beginRead(prefs, kNamespace)) return c;
    c.enabled = prefs.getBool(kKeyEnabled, false);
    c.ip = prefs.getUInt(kKeyIp, 0);
    c.mask = prefs.getUInt(kKeyMask, 0);
    c.gateway = prefs.getUInt(kKeyGateway, 0);
    c.dns1 = prefs.getUInt(kKeyDns1, 0);
    c.dns2 = prefs.getUInt(kKeyDns2, 0);
    prefs.end();
    StaticIp::Field field = StaticIp::Field::NONE;
    const StaticIp::Error error = StaticIp::validate(c, field);
    if (error != StaticIp::Error::NONE) {
        AppLogger::log("WARN", "[NETWORK] Saved static IP not valid (%s): using DHCP", StaticIp::errorMessage(error));
        c.enabled = false;
    }
    return c;
}

bool StaticIpStore::save(const StaticIpConfig& c) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return false;
    bool ok = prefs.putBool(kKeyEnabled, c.enabled) > 0;
    ok = prefs.putUInt(kKeyIp, c.ip) > 0 && ok;
    ok = prefs.putUInt(kKeyMask, c.mask) > 0 && ok;
    ok = prefs.putUInt(kKeyGateway, c.gateway) > 0 && ok;
    ok = prefs.putUInt(kKeyDns1, c.dns1) > 0 && ok;
    ok = prefs.putUInt(kKeyDns2, c.dns2) > 0 && ok;
    prefs.end();
    return ok;
}
