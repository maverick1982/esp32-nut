#ifndef LED_API_JSON_H
#define LED_API_JSON_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include "LedPolicy.h"

/**
 * JSON of the LED customization (GET and POST /api/led, POST /api/led/preview). Pure
 * functions like WebApiJson: the handlers in WebConfigServer only read the body, call these
 * and send the result, so everything here is covered by native tests.
 */
// The clock of the device, for the night mode part of the page: the time the LED uses and
// whether night mode is on right now
struct LedClockInfo {
    bool time_ok;        // network time synchronized
    int hour, minute;    // local time of the zone below, when time_ok
    String zone;         // time zone of the Time settings ("UTC", "Asia/Jakarta")
    bool night_active;   // the LED is in night mode right now
};

struct LedApiJson {
    // GET /api/led: {"states":[{"key","color":"#rrggbb","color2":"#rrggbb","pattern"}],
    // "patterns":[keys],"low_pct","medium_pct","full_pct","night":{"on","start","end","level"},
    // "boot_test","time_ok","clock":"HH:MM" (only with time_ok),"zone","night_active"}.
    // color2 is the second colour of the alternating patterns.
    // states are the customizable ones in page order (AP mode is fixed); the clock fields tell
    // what time the board has (night mode needs the network time) and whether night mode is on
    static String settingsJson(const LedSettings& settings, const LedClockInfo& clock);

    // POST /api/led: every field optional, the ones sent replace the current ones:
    // "reset":true (back to the defaults first),
    // "states":{key:{"color":"#rrggbb","color2":"#rrggbb","pattern"}},
    // "low_pct" 5-50, "medium_pct" 20-90 (above low_pct), "full_pct" 80-100, "boot_test",
    // "night":{"on","start" 0-23,"end" 0-23,"level" 0-5}.
    // 0 with next filled; otherwise 400 {"error"}: "Invalid request", "Invalid state",
    // "Invalid color", "Invalid pattern", "Invalid low battery threshold",
    // "Invalid medium battery threshold", "Medium battery threshold must be above the low one",
    // "Invalid full battery threshold", "Invalid night mode hour", "Invalid night mode level"
    static int checkSettingsBody(JsonVariantConst body, const LedSettings& current,
                                 LedSettings& next, String& response);

    // POST /api/led/preview: {"state":"on_battery"} shows that state for a few seconds, with
    // the saved style unless "color", "color2" ("#rrggbb") and/or "pattern" are sent, so the
    // page can try what is being edited before saving it; {"locate":true} blinks the LED
    // white so the board can be found (locate set); {"state":""} or {"locate":false} stops
    // it. 0 with clear, locate, or state and style, filled; otherwise 400 {"error"}:
    // "Invalid request", "Invalid state", "Invalid color" or "Invalid pattern"
    static int checkPreviewBody(JsonVariantConst body, const LedSettings& current, bool& clear,
                                bool& locate, LedState& state, LedStyle& style, String& response);
};

#endif // LED_API_JSON_H
