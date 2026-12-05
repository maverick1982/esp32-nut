#ifndef LED_POLICY_H
#define LED_POLICY_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>

/**
 * @brief Pure logic of the status LED: states, patterns, user settings and the mapping from
 * the system and UPS state to a LED state.
 *
 * No Arduino or hardware include, so it runs in the native unit tests. DiagnosticLED only
 * draws what this header decides.
 */

// States of the status LED. The first four keep their historical values (the board tests
// and computeSystemState() use them); the others show the UPS status.
enum LedState : uint8_t {
    CONNECTING = 0,    // waiting for the network
    OPERATIONAL = 1,   // network and UPS up, status of the UPS unknown (legacy, = ONLINE_FULL)
    ERROR = 2,         // network up, UPS not detected
    AP_MODE = 3,       // configuration access point (fixed pattern, not customizable)
    ONLINE_FULL = 4,   // on mains, battery full
    ONLINE_CHARGING = 5,  // on mains, battery charging
    ON_BATTERY = 6,    // mains lost, running on battery, charge still good
    LOW_BATTERY = 7,   // on battery and almost empty
    UPS_ALARM = 8,     // overload, replace battery or alarm flag of the UPS
    DATA_STALE = 9,    // UPS connected but not answering
    ON_BATTERY_MEDIUM = 10  // on battery, charge between the low and the medium threshold
};
static const uint8_t LED_STATE_COUNT = 11;

enum class LedPattern : uint8_t {
    SOLID = 0,
    BLINK_SLOW,   // period 1 s
    BLINK_FAST,   // period 125 ms
    PULSE_SLOW,   // breathing, period 3 s
    PULSE_FAST,   // breathing, period 0.8 s
    HEARTBEAT,    // short flash every 5 s (DiagnosticLED keeps it edge-triggered, as it always was)
    OFF,          // dark
    ALTERNATE_SLOW,  // colour 1 then colour 2, 1 s each
    ALTERNATE_FAST,  // colour 1 then colour 2, 250 ms each
    COUNT
};

// Colour and pattern of a state. The second colour is only used by the alternating patterns
struct LedStyle {
    uint8_t r, g, b;
    uint8_t r2, g2, b2;
    LedPattern pattern;
};

// Brightness 0-255 of a pattern, t_ms = time since the state started. A blink starts dark
// (as the historical CONNECTING and ERROR patterns), a pulse starts from zero.
inline uint8_t ledPulse(uint32_t phase, uint32_t period) {
    uint32_t half = period / 2;
    uint32_t v = phase < half ? phase : period - phase;  // 0..half
    uint32_t lin = v * 255u / half;
    return (uint8_t)((lin * lin + 127u) / 255u);          // squared: closer to what the eye sees
}

inline uint8_t ledPatternLevel(LedPattern p, uint32_t t_ms) {
    switch (p) {
        case LedPattern::SOLID:      return 255;
        case LedPattern::BLINK_SLOW: return (t_ms % 1000u) >= 500u ? 255 : 0;
        case LedPattern::BLINK_FAST: return (t_ms % 125u) >= 62u ? 255 : 0;
        case LedPattern::PULSE_SLOW: return ledPulse(t_ms % 3000u, 3000u);
        case LedPattern::PULSE_FAST: return ledPulse(t_ms % 800u, 800u);
        case LedPattern::HEARTBEAT:  return (t_ms % 5100u) >= 5000u ? 255 : 0;
        case LedPattern::ALTERNATE_SLOW:
        case LedPattern::ALTERNATE_FAST: return 255;
        default:                     return 0;
    }
}

// true when an alternating pattern shows its second colour at t_ms (it starts with the first)
inline bool ledPatternSecondColor(LedPattern p, uint32_t t_ms) {
    switch (p) {
        case LedPattern::ALTERNATE_SLOW: return (t_ms % 2000u) >= 1000u;
        case LedPattern::ALTERNATE_FAST: return (t_ms % 500u) >= 250u;
        default:                         return false;
    }
}

// ---------------------------------------------------------------------------------------
// User settings
// ---------------------------------------------------------------------------------------

struct LedSettings {
    LedStyle styles[LED_STATE_COUNT];  // indexed by LedState; AP_MODE is always the default
    uint8_t low_pct;                   // 5-50: on battery at or below this = LOW_BATTERY
    uint8_t medium_pct;                // 20-90, above low_pct: on battery below this = medium
    uint8_t full_pct;                  // 80-100: on mains at or above this = full (a LiFePO4
                                       // battery sits at 97-98%, never at 100%)
    bool night_on;                     // night mode: other brightness in a time window
    uint8_t night_start;               // hour 0-23, local time
    uint8_t night_end;                 // hour 0-23, local time (exclusive)
    uint8_t night_level;               // 0 = LED off, 1-5 = brightness level
    bool boot_test;                    // red, green, blue for a moment when the board starts (off by default)
};

inline LedStyle ledStyle(uint8_t r, uint8_t g, uint8_t b, LedPattern p) {
    LedStyle st = { r, g, b, 0, 0, 0, p };
    return st;
}
inline LedStyle ledStyleAlt(uint8_t r, uint8_t g, uint8_t b, uint8_t r2, uint8_t g2, uint8_t b2, LedPattern p) {
    LedStyle st = { r, g, b, r2, g2, b2, p };
    return st;
}

inline LedSettings ledDefaults() {
    LedSettings s;
    memset(&s, 0, sizeof(s));
    s.styles[CONNECTING]        = ledStyle(255, 255, 0,   LedPattern::BLINK_SLOW);
    s.styles[OPERATIONAL]       = ledStyle(0,   255, 0,   LedPattern::HEARTBEAT);
    s.styles[ERROR]             = ledStyle(255, 0,   0,   LedPattern::BLINK_FAST);
    s.styles[AP_MODE]           = ledStyle(0,   0,   255, LedPattern::SOLID);
    s.styles[ONLINE_FULL]       = ledStyle(0,   255, 0,   LedPattern::HEARTBEAT);
    s.styles[ONLINE_CHARGING]   = ledStyle(0,   255, 0,   LedPattern::PULSE_SLOW);
    // On battery: orange, alternating with the colour of the charge left
    s.styles[ON_BATTERY]        = ledStyleAlt(255, 100, 0, 0,   255, 0, LedPattern::ALTERNATE_SLOW);  // good: green
    s.styles[ON_BATTERY_MEDIUM] = ledStyleAlt(255, 100, 0, 255, 220, 0, LedPattern::ALTERNATE_SLOW); // medium: yellow
    s.styles[LOW_BATTERY]       = ledStyleAlt(255, 100, 0, 255, 0,   0, LedPattern::ALTERNATE_FAST); // low: red
    s.styles[UPS_ALARM]         = ledStyle(160, 0,   255, LedPattern::BLINK_FAST);
    s.styles[DATA_STALE]        = ledStyle(0,   200, 255, LedPattern::BLINK_SLOW);
    s.low_pct = 20;
    s.medium_pct = 50;
    s.full_pct = 95;
    s.night_on = false;
    s.night_start = 22;
    s.night_end = 6;
    s.night_level = 1;
    s.boot_test = false;   // opt-in: it holds the start for 0.75 s
    return s;
}

// A value outside its range goes back to the default, so a corrupted NVS entry never
// leaves the LED unusable (same rule as sanitize() of the board settings).
inline LedSettings ledSanitize(LedSettings s) {
    const LedSettings d = ledDefaults();
    for (uint8_t i = 0; i < LED_STATE_COUNT; i++) {
        if ((uint8_t)s.styles[i].pattern >= (uint8_t)LedPattern::COUNT) s.styles[i] = d.styles[i];
    }
    s.styles[AP_MODE] = d.styles[AP_MODE];
    if (s.low_pct < 5 || s.low_pct > 50) s.low_pct = d.low_pct;
    if (s.medium_pct < 20 || s.medium_pct > 90) s.medium_pct = d.medium_pct;
    if (s.medium_pct <= s.low_pct) s.medium_pct = (uint8_t)(s.low_pct + 5);  // always above low
    if (s.full_pct < 80 || s.full_pct > 100) s.full_pct = d.full_pct;
    if (s.night_start > 23) s.night_start = d.night_start;
    if (s.night_end > 23) s.night_end = d.night_end;
    if (s.night_level > 5) s.night_level = d.night_level;
    return s;
}

// The style of a state; OPERATIONAL follows ONLINE_FULL
inline const LedStyle& ledStyleFor(const LedSettings& s, LedState st) {
    if (st == OPERATIONAL) return s.styles[ONLINE_FULL];
    return s.styles[st < LED_STATE_COUNT ? st : CONNECTING];
}

// ---- NVS blob: version byte, 7 bytes per state (r, g, b, r2, g2, b2, pattern), then the numbers ----
static const size_t LED_BLOB_SIZE = 1 + (size_t)LED_STATE_COUNT * 7 + 8;
static const uint8_t LED_BLOB_VERSION = 2;

inline size_t ledSerialize(const LedSettings& s, uint8_t* out) {
    size_t n = 0;
    out[n++] = LED_BLOB_VERSION;
    for (uint8_t i = 0; i < LED_STATE_COUNT; i++) {
        out[n++] = s.styles[i].r;
        out[n++] = s.styles[i].g;
        out[n++] = s.styles[i].b;
        out[n++] = s.styles[i].r2;
        out[n++] = s.styles[i].g2;
        out[n++] = s.styles[i].b2;
        out[n++] = (uint8_t)s.styles[i].pattern;
    }
    out[n++] = s.low_pct;
    out[n++] = s.medium_pct;
    out[n++] = s.full_pct;
    out[n++] = s.night_on ? 1 : 0;
    out[n++] = s.night_start;
    out[n++] = s.night_end;
    out[n++] = s.night_level;
    out[n++] = s.boot_test ? 1 : 0;
    return n;
}

// false: wrong size or version, the caller keeps the defaults
inline bool ledDeserialize(const uint8_t* in, size_t n, LedSettings& out) {
    if (!in || n != LED_BLOB_SIZE || in[0] != LED_BLOB_VERSION) return false;
    LedSettings s = ledDefaults();
    size_t p = 1;
    for (uint8_t i = 0; i < LED_STATE_COUNT; i++) {
        s.styles[i].r = in[p++];
        s.styles[i].g = in[p++];
        s.styles[i].b = in[p++];
        s.styles[i].r2 = in[p++];
        s.styles[i].g2 = in[p++];
        s.styles[i].b2 = in[p++];
        s.styles[i].pattern = (LedPattern)in[p++];
    }
    s.low_pct = in[p++];
    s.medium_pct = in[p++];
    s.full_pct = in[p++];
    s.night_on = in[p++] != 0;
    s.night_start = in[p++];
    s.night_end = in[p++];
    s.night_level = in[p++];
    s.boot_test = in[p++] != 0;
    out = ledSanitize(s);
    return true;
}

// ---------------------------------------------------------------------------------------
// From the system and UPS state to a LED state
// ---------------------------------------------------------------------------------------

// The status of the UPS the LED looks at, one bit per NUT token. They come from the flags of the UPS
// data (core/ups_led_flags.h), so the LED state is worked out without building the status String
enum LedUpsFlag : uint8_t {
    LED_UPS_OL = 1,      // on mains
    LED_UPS_OB = 2,      // on battery
    LED_UPS_LB = 4,      // low battery
    LED_UPS_CHRG = 8,    // charging
    LED_UPS_RB = 16,     // replace battery
    LED_UPS_OVER = 32,   // overload
    LED_UPS_ALARM = 64   // an alarm is published
};

struct LedInputs {
    bool ap_mode;
    bool wifi_connected;
    bool ups_connected;
    bool data_stale;
    uint8_t status;      // LedUpsFlag bits; 0 = the UPS reports no state the LED knows
    int battery_pct;     // battery.charge, -1 when the UPS does not report it
};

// Exact token of a NUT status string: "OL" does not match "OL2"
inline bool ledHasToken(const char* status, const char* token) {
    if (!status || !token || !*token) return false;
    const size_t n = strlen(token);
    const char* p = status;
    while (*p) {
        while (*p == ' ') p++;
        const char* start = p;
        while (*p && *p != ' ') p++;
        if ((size_t)(p - start) == n && strncmp(start, token, n) == 0) return true;
    }
    return false;
}

// The flags of a NUT status string ("OL CHRG"); for tests and for anything that only has the string
inline uint8_t ledFlagsFromStatus(const char* status) {
    uint8_t f = 0;
    if (ledHasToken(status, "OL")) f |= LED_UPS_OL;
    if (ledHasToken(status, "OB")) f |= LED_UPS_OB;
    if (ledHasToken(status, "LB")) f |= LED_UPS_LB;
    if (ledHasToken(status, "CHRG")) f |= LED_UPS_CHRG;
    if (ledHasToken(status, "RB")) f |= LED_UPS_RB;
    if (ledHasToken(status, "OVER")) f |= LED_UPS_OVER;
    if (ledHasToken(status, "ALARM")) f |= LED_UPS_ALARM;
    return f;
}

// Priority: access point, network, UPS missing, UPS silent, then the UPS status itself.
// On battery (good, medium or low charge) comes before alarms (the more urgent news); an
// unknown status keeps the historical OPERATIONAL pattern.
inline LedState ledComputeState(const LedInputs& in, const LedSettings& cfg) {
    if (in.ap_mode) return AP_MODE;
    if (!in.wifi_connected) return CONNECTING;
    if (!in.ups_connected) return ERROR;
    if (in.data_stale) return DATA_STALE;

    const bool known_pct = in.battery_pct >= 0;
    if (in.status & LED_UPS_OB) {
        // The charge left sets the colour that alternates with the orange; without a
        // percentage only the LB flag can say it is low
        const bool low = (in.status & LED_UPS_LB) || (known_pct && in.battery_pct <= (int)cfg.low_pct);
        if (low) return LOW_BATTERY;
        if (known_pct && in.battery_pct < (int)cfg.medium_pct) return ON_BATTERY_MEDIUM;
        return ON_BATTERY;
    }
    if (in.status & (LED_UPS_OVER | LED_UPS_RB | LED_UPS_ALARM)) {
        return UPS_ALARM;
    }
    if (in.status & LED_UPS_OL) {
        // The percentage decides when the UPS reports it, so "full" is the user's threshold
        const bool charging = known_pct ? in.battery_pct < (int)cfg.full_pct
                                        : (in.status & LED_UPS_CHRG) != 0;
        return charging ? ONLINE_CHARGING : ONLINE_FULL;
    }
    return OPERATIONAL;
}

// Night mode window (hours of the local time); a window with the same start and end never
// applies. hour -1 = time not synchronized: the normal brightness stays.
inline bool ledNightActive(const LedSettings& s, int hour) {
    if (!s.night_on || hour < 0 || hour > 23) return false;
    if (s.night_start == s.night_end) return false;
    if (s.night_start < s.night_end) return hour >= s.night_start && hour < s.night_end;
    return hour >= s.night_start || hour < s.night_end;  // crosses midnight
}

// ---------------------------------------------------------------------------------------
// Names used by the web API
// ---------------------------------------------------------------------------------------

struct LedStateName { LedState state; const char* key; };

// The states the user can customize, in the order of the web page
static const LedStateName LED_CONFIG_STATES[] = {
    { ONLINE_FULL,     "online_full" },
    { ONLINE_CHARGING, "online_charging" },
    { ON_BATTERY,      "on_battery" },
    { ON_BATTERY_MEDIUM, "on_battery_medium" },
    { LOW_BATTERY,     "low_battery" },
    { UPS_ALARM,       "alarm" },
    { DATA_STALE,      "data_stale" },
    { ERROR,           "error" },
    { CONNECTING,      "connecting" },
};
static const size_t LED_CONFIG_STATE_COUNT = sizeof(LED_CONFIG_STATES) / sizeof(LED_CONFIG_STATES[0]);

static const char* const LED_PATTERN_KEYS[] = {
    "solid", "blink_slow", "blink_fast", "pulse_slow", "pulse_fast", "heartbeat", "off",
    "alternate_slow", "alternate_fast"
};
static const size_t LED_PATTERN_KEY_COUNT = sizeof(LED_PATTERN_KEYS) / sizeof(LED_PATTERN_KEYS[0]);

inline bool ledStateFromKey(const char* key, LedState& out) {
    if (!key) return false;
    for (size_t i = 0; i < LED_CONFIG_STATE_COUNT; i++) {
        if (strcmp(key, LED_CONFIG_STATES[i].key) == 0) { out = LED_CONFIG_STATES[i].state; return true; }
    }
    return false;
}

inline bool ledPatternFromKey(const char* key, LedPattern& out) {
    if (!key) return false;
    for (size_t i = 0; i < LED_PATTERN_KEY_COUNT; i++) {
        if (strcmp(key, LED_PATTERN_KEYS[i]) == 0) { out = (LedPattern)i; return true; }
    }
    return false;
}

inline const char* ledPatternKey(LedPattern p) {
    return (size_t)p < LED_PATTERN_KEY_COUNT ? LED_PATTERN_KEYS[(size_t)p] : "solid";
}

#endif // LED_POLICY_H
