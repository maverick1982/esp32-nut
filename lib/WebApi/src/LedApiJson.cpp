#include "LedApiJson.h"
#include <string>

namespace {

int ledError(String& response, int status, const char* message) {
    // The messages are constants without characters to escape
    response = String("{\"error\":\"") + message + "\"}";
    return status;
}

// "#rrggbb" (case-insensitive); nothing else: no short form, no names
bool parseHexColor(const char* s, uint8_t& r, uint8_t& g, uint8_t& b) {
    if (!s || strlen(s) != 7 || s[0] != '#') return false;
    uint8_t v[3];
    for (int i = 0; i < 3; i++) {
        uint8_t byte = 0;
        for (int k = 0; k < 2; k++) {
            const char c = s[1 + i * 2 + k];
            uint8_t nib;
            if (c >= '0' && c <= '9') nib = c - '0';
            else if (c >= 'a' && c <= 'f') nib = 10 + (c - 'a');
            else if (c >= 'A' && c <= 'F') nib = 10 + (c - 'A');
            else return false;
            byte = (uint8_t)((byte << 4) | nib);
        }
        v[i] = byte;
    }
    r = v[0];
    g = v[1];
    b = v[2];
    return true;
}

// Integer in [lo, hi]; is<int>() is false for a float with a fraction, a string and a bool
bool readInt(JsonVariantConst v, int lo, int hi, uint8_t& out) {
    if (!v.is<int>()) return false;
    const int n = v.as<int>();
    if (n < lo || n > hi) return false;
    out = (uint8_t)n;
    return true;
}

}  // namespace

String LedApiJson::settingsJson(const LedSettings& settings, const LedClockInfo& clock) {
    JsonDocument doc;
    JsonArray states = doc["states"].to<JsonArray>();
    for (size_t i = 0; i < LED_CONFIG_STATE_COUNT; i++) {
        const LedStyle& st = settings.styles[LED_CONFIG_STATES[i].state];
        JsonObject o = states.add<JsonObject>();
        o["key"] = LED_CONFIG_STATES[i].key;
        char color[8];
        snprintf(color, sizeof(color), "#%02x%02x%02x", st.r, st.g, st.b);
        o["color"] = color;
        char color2[8];
        snprintf(color2, sizeof(color2), "#%02x%02x%02x", st.r2, st.g2, st.b2);
        o["color2"] = color2;
        o["pattern"] = ledPatternKey(st.pattern);
    }
    JsonArray patterns = doc["patterns"].to<JsonArray>();
    for (size_t i = 0; i < LED_PATTERN_KEY_COUNT; i++) patterns.add(LED_PATTERN_KEYS[i]);
    doc["low_pct"] = settings.low_pct;
    doc["medium_pct"] = settings.medium_pct;
    doc["full_pct"] = settings.full_pct;
    doc["boot_test"] = settings.boot_test;
    JsonObject night = doc["night"].to<JsonObject>();
    night["on"] = settings.night_on;
    night["start"] = settings.night_start;
    night["end"] = settings.night_end;
    night["level"] = settings.night_level;
    doc["time_ok"] = clock.time_ok;
    if (clock.time_ok) {
        char hhmm[8];
        snprintf(hhmm, sizeof(hhmm), "%02d:%02d", clock.hour, clock.minute);
        doc["clock"] = hhmm;
    }
    doc["zone"] = clock.zone.c_str();
    doc["night_active"] = clock.night_active;
    std::string out;
    serializeJson(doc, out);
    return String(out.c_str());
}

int LedApiJson::checkSettingsBody(JsonVariantConst body, const LedSettings& current,
                                  LedSettings& next, String& response) {
    next = current;
    if (!body.is<JsonObjectConst>()) return ledError(response, 400, "Invalid request");
    JsonObjectConst obj = body.as<JsonObjectConst>();

    if (obj["reset"].is<bool>() && obj["reset"].as<bool>()) next = ledDefaults();

    JsonVariantConst states = obj["states"];
    if (!states.isNull()) {
        if (!states.is<JsonObjectConst>()) return ledError(response, 400, "Invalid request");
        for (JsonPairConst kv : states.as<JsonObjectConst>()) {
            LedState st;
            if (!ledStateFromKey(kv.key().c_str(), st)) return ledError(response, 400, "Invalid state");
            if (!kv.value().is<JsonObjectConst>()) return ledError(response, 400, "Invalid request");
            JsonObjectConst entry = kv.value().as<JsonObjectConst>();
            LedStyle style = next.styles[st];
            if (!entry["color"].isNull()) {
                const char* hex = entry["color"].is<const char*>() ? entry["color"].as<const char*>() : nullptr;
                if (!parseHexColor(hex, style.r, style.g, style.b)) return ledError(response, 400, "Invalid color");
            }
            if (!entry["color2"].isNull()) {
                const char* hex = entry["color2"].is<const char*>() ? entry["color2"].as<const char*>() : nullptr;
                if (!parseHexColor(hex, style.r2, style.g2, style.b2)) return ledError(response, 400, "Invalid color");
            }
            if (!entry["pattern"].isNull()) {
                const char* key = entry["pattern"].is<const char*>() ? entry["pattern"].as<const char*>() : nullptr;
                if (!ledPatternFromKey(key, style.pattern)) return ledError(response, 400, "Invalid pattern");
            }
            next.styles[st] = style;
        }
    }

    if (!obj["low_pct"].isNull() && !readInt(obj["low_pct"], 5, 50, next.low_pct)) {
        return ledError(response, 400, "Invalid low battery threshold");
    }
    if (!obj["medium_pct"].isNull() && !readInt(obj["medium_pct"], 20, 90, next.medium_pct)) {
        return ledError(response, 400, "Invalid medium battery threshold");
    }
    if (next.medium_pct <= next.low_pct) {
        return ledError(response, 400, "Medium battery threshold must be above the low one");
    }
    if (!obj["full_pct"].isNull() && !readInt(obj["full_pct"], 80, 100, next.full_pct)) {
        return ledError(response, 400, "Invalid full battery threshold");
    }
    if (!obj["boot_test"].isNull()) {
        if (!obj["boot_test"].is<bool>()) return ledError(response, 400, "Invalid request");
        next.boot_test = obj["boot_test"].as<bool>();
    }

    JsonVariantConst night = obj["night"];
    if (!night.isNull()) {
        if (!night.is<JsonObjectConst>()) return ledError(response, 400, "Invalid request");
        JsonObjectConst n = night.as<JsonObjectConst>();
        if (!n["on"].isNull()) {
            if (!n["on"].is<bool>()) return ledError(response, 400, "Invalid request");
            next.night_on = n["on"].as<bool>();
        }
        if (!n["start"].isNull() && !readInt(n["start"], 0, 23, next.night_start)) {
            return ledError(response, 400, "Invalid night mode hour");
        }
        if (!n["end"].isNull() && !readInt(n["end"], 0, 23, next.night_end)) {
            return ledError(response, 400, "Invalid night mode hour");
        }
        if (!n["level"].isNull() && !readInt(n["level"], 0, 5, next.night_level)) {
            return ledError(response, 400, "Invalid night mode level");
        }
    }

    // AP mode never changes, whatever the body says
    next.styles[AP_MODE] = ledDefaults().styles[AP_MODE];
    response = "";
    return 0;
}

int LedApiJson::checkPreviewBody(JsonVariantConst body, const LedSettings& current, bool& clear,
                                 bool& locate, LedState& state, LedStyle& style, String& response) {
    clear = false;
    locate = false;
    if (!body.is<JsonObjectConst>()) return ledError(response, 400, "Invalid request");
    JsonObjectConst obj = body.as<JsonObjectConst>();

    if (!obj["locate"].isNull()) {
        if (!obj["locate"].is<bool>()) return ledError(response, 400, "Invalid request");
        if (obj["locate"].as<bool>()) {
            // White, fast blink: no state has it, so the board stands out among others
            locate = true;
            state = CONNECTING;
            style = ledStyle(255, 255, 255, LedPattern::BLINK_FAST);
        } else {
            clear = true;
        }
        response = "";
        return 0;
    }

    JsonVariantConst v = obj["state"];
    if (!v.is<const char*>()) return ledError(response, 400, "Invalid request");
    const char* key = v.as<const char*>();
    if (key[0] == '\0') {
        clear = true;
        response = "";
        return 0;
    }
    if (!ledStateFromKey(key, state)) return ledError(response, 400, "Invalid state");

    style = current.styles[state];
    if (!obj["color"].isNull()) {
        const char* hex = obj["color"].is<const char*>() ? obj["color"].as<const char*>() : nullptr;
        if (!parseHexColor(hex, style.r, style.g, style.b)) return ledError(response, 400, "Invalid color");
    }
    if (!obj["color2"].isNull()) {
        const char* hex = obj["color2"].is<const char*>() ? obj["color2"].as<const char*>() : nullptr;
        if (!parseHexColor(hex, style.r2, style.g2, style.b2)) return ledError(response, 400, "Invalid color");
    }
    if (!obj["pattern"].isNull()) {
        const char* pat = obj["pattern"].is<const char*>() ? obj["pattern"].as<const char*>() : nullptr;
        if (!ledPatternFromKey(pat, style.pattern)) return ledError(response, 400, "Invalid pattern");
    }
    response = "";
    return 0;
}
