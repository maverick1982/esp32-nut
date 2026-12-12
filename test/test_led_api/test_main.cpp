#include <Arduino.h>
#include <unity.h>
#include <ArduinoJson.h>
#include "LedApiJson.h"

void setUp(void) {}
void tearDown(void) {}

// Parses a body and checks it: returns the HTTP-like status (0 = accepted)
static int check(const char* body, const LedSettings& cur, LedSettings& next, String& response) {
    JsonDocument doc;
    if (deserializeJson(doc, body)) return -1;
    return LedApiJson::checkSettingsBody(doc.as<JsonVariantConst>(), cur, next, response);
}

static LedClockInfo clockInfo(bool time_ok, int hour, int minute, const char* zone, bool night) {
    LedClockInfo c;
    c.time_ok = time_ok;
    c.hour = hour;
    c.minute = minute;
    c.zone = zone;
    c.night_active = night;
    return c;
}

void test_settings_json_lists_the_states_in_page_order(void) {
    JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, LedApiJson::settingsJson(ledDefaults(), clockInfo(true, 22, 41, "Asia/Jakarta", true)).c_str()));
    JsonArray states = doc["states"].as<JsonArray>();
    TEST_ASSERT_EQUAL(LED_CONFIG_STATE_COUNT, states.size());
    TEST_ASSERT_EQUAL_STRING("online_full", states[0]["key"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("#00ff00", states[0]["color"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("heartbeat", states[0]["pattern"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("on_battery", states[2]["key"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("#ff6400", states[2]["color"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("#00ff00", states[2]["color2"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("alternate_slow", states[2]["pattern"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("on_battery_medium", states[3]["key"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("#ffdc00", states[3]["color2"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("low_battery", states[4]["key"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("alternate_fast", states[4]["pattern"].as<const char*>());
}

void test_settings_json_has_no_ap_mode_and_all_patterns(void) {
    JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, LedApiJson::settingsJson(ledDefaults(), clockInfo(false, 0, 0, "UTC", false)).c_str()));
    for (JsonObject s : doc["states"].as<JsonArray>()) {
        TEST_ASSERT_TRUE(strcmp(s["key"].as<const char*>(), "ap_mode") != 0);
    }
    TEST_ASSERT_EQUAL(LED_PATTERN_KEY_COUNT, doc["patterns"].as<JsonArray>().size());
    TEST_ASSERT_EQUAL(20, doc["low_pct"].as<int>());
    TEST_ASSERT_EQUAL(50, doc["medium_pct"].as<int>());
    TEST_ASSERT_EQUAL(95, doc["full_pct"].as<int>());
    TEST_ASSERT_FALSE(doc["boot_test"].as<bool>());   // the colour test at start is opt-in
    TEST_ASSERT_FALSE(doc["night"]["on"].as<bool>());
    TEST_ASSERT_EQUAL(22, doc["night"]["start"].as<int>());
    TEST_ASSERT_EQUAL(6, doc["night"]["end"].as<int>());
    TEST_ASSERT_EQUAL(1, doc["night"]["level"].as<int>());
    TEST_ASSERT_FALSE(doc["time_ok"].as<bool>());
    TEST_ASSERT_TRUE(doc["clock"].isNull());               // no time, no clock
    TEST_ASSERT_EQUAL_STRING("UTC", doc["zone"].as<const char*>());
    TEST_ASSERT_FALSE(doc["night_active"].as<bool>());
}

void test_settings_json_reports_the_clock_and_night_mode(void) {
    JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, LedApiJson::settingsJson(ledDefaults(), clockInfo(true, 7, 5, "Asia/Jakarta", true)).c_str()));
    TEST_ASSERT_TRUE(doc["time_ok"].as<bool>());
    TEST_ASSERT_EQUAL_STRING("07:05", doc["clock"].as<const char*>());   // zero padded
    TEST_ASSERT_EQUAL_STRING("Asia/Jakarta", doc["zone"].as<const char*>());
    TEST_ASSERT_TRUE(doc["night_active"].as<bool>());
}

void test_body_full_update(void) {
    LedSettings next;
    String resp;
    const char* body =
        "{\"states\":{\"low_battery\":{\"color\":\"#0A0B0C\",\"color2\":\"#010203\",\"pattern\":\"blink_fast\"}},"
        "\"low_pct\":35,\"medium_pct\":65,\"full_pct\":92,\"boot_test\":false,"
        "\"night\":{\"on\":true,\"start\":21,\"end\":7,\"level\":0}}";
    TEST_ASSERT_EQUAL(0, check(body, ledDefaults(), next, resp));
    TEST_ASSERT_EQUAL_UINT8(0x0A, next.styles[LOW_BATTERY].r);
    TEST_ASSERT_EQUAL_UINT8(0x0B, next.styles[LOW_BATTERY].g);
    TEST_ASSERT_EQUAL_UINT8(0x0C, next.styles[LOW_BATTERY].b);
    TEST_ASSERT_EQUAL_UINT8(0x01, next.styles[LOW_BATTERY].r2);
    TEST_ASSERT_EQUAL_UINT8(0x03, next.styles[LOW_BATTERY].b2);
    TEST_ASSERT_TRUE(next.styles[LOW_BATTERY].pattern == LedPattern::BLINK_FAST);
    TEST_ASSERT_EQUAL_UINT8(35, next.low_pct);
    TEST_ASSERT_EQUAL_UINT8(65, next.medium_pct);
    TEST_ASSERT_EQUAL_UINT8(92, next.full_pct);
    TEST_ASSERT_FALSE(next.boot_test);
    TEST_ASSERT_TRUE(next.night_on);
    TEST_ASSERT_EQUAL_UINT8(21, next.night_start);
    TEST_ASSERT_EQUAL_UINT8(7, next.night_end);
    TEST_ASSERT_EQUAL_UINT8(0, next.night_level);
}

void test_body_partial_keeps_the_rest(void) {
    LedSettings cur = ledDefaults();
    cur.low_pct = 33;
    cur.styles[ON_BATTERY] = ledStyle(1, 2, 3, LedPattern::SOLID);
    LedSettings next;
    String resp;
    TEST_ASSERT_EQUAL(0, check("{\"states\":{\"on_battery\":{\"pattern\":\"pulse_slow\"}}}", cur, next, resp));
    TEST_ASSERT_TRUE(next.styles[ON_BATTERY].pattern == LedPattern::PULSE_SLOW);
    TEST_ASSERT_EQUAL_UINT8(0, next.styles[ON_BATTERY].r2);   // second colour untouched
    TEST_ASSERT_EQUAL_UINT8(1, next.styles[ON_BATTERY].r);   // colour untouched
    TEST_ASSERT_EQUAL_UINT8(33, next.low_pct);               // threshold untouched
    TEST_ASSERT_EQUAL(0, check("{}", cur, next, resp));
    TEST_ASSERT_EQUAL_UINT8(33, next.low_pct);
}

void test_body_reset_restores_the_defaults(void) {
    LedSettings cur = ledDefaults();
    cur.low_pct = 33;
    cur.styles[ON_BATTERY] = ledStyle(1, 2, 3, LedPattern::SOLID);
    LedSettings next;
    String resp;
    TEST_ASSERT_EQUAL(0, check("{\"reset\":true}", cur, next, resp));
    TEST_ASSERT_EQUAL_UINT8(20, next.low_pct);
    TEST_ASSERT_EQUAL_UINT8(255, next.styles[ON_BATTERY].r);
    TEST_ASSERT_TRUE(next.styles[ON_BATTERY].pattern == LedPattern::ALTERNATE_SLOW);
}

void test_a_full_threshold_for_a_lifepo4_battery_is_accepted(void) {
    LedSettings next;
    String resp;
    TEST_ASSERT_EQUAL(0, check("{\"full_pct\":96}", ledDefaults(), next, resp));
    TEST_ASSERT_EQUAL_UINT8(96, next.full_pct);
    TEST_ASSERT_EQUAL(0, check("{\"full_pct\":80}", ledDefaults(), next, resp));
}

void test_body_errors(void) {
    LedSettings next;
    String resp;
    const LedSettings d = ledDefaults();
    TEST_ASSERT_EQUAL(400, check("[]", d, next, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Invalid request\"}", resp.c_str());
    TEST_ASSERT_EQUAL(400, check("{\"states\":{\"ap_mode\":{\"color\":\"#ffffff\"}}}", d, next, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Invalid state\"}", resp.c_str());
    TEST_ASSERT_EQUAL(400, check("{\"states\":{\"alarm\":{\"color\":\"red\"}}}", d, next, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Invalid color\"}", resp.c_str());
    TEST_ASSERT_EQUAL(400, check("{\"states\":{\"alarm\":{\"color\":\"#fff\"}}}", d, next, resp));
    TEST_ASSERT_EQUAL(400, check("{\"states\":{\"alarm\":{\"color\":\"#gg0000\"}}}", d, next, resp));
    TEST_ASSERT_EQUAL(400, check("{\"states\":{\"alarm\":{\"color\":12}}}", d, next, resp));
    TEST_ASSERT_EQUAL(400, check("{\"states\":{\"alarm\":{\"pattern\":\"strobe\"}}}", d, next, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Invalid pattern\"}", resp.c_str());
    TEST_ASSERT_EQUAL(400, check("{\"low_pct\":4}", d, next, resp));
    TEST_ASSERT_EQUAL(400, check("{\"low_pct\":51}", d, next, resp));
    TEST_ASSERT_EQUAL(400, check("{\"low_pct\":\"20\"}", d, next, resp));
    TEST_ASSERT_EQUAL(400, check("{\"low_pct\":20.5}", d, next, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Invalid low battery threshold\"}", resp.c_str());
    TEST_ASSERT_EQUAL(400, check("{\"medium_pct\":19}", d, next, resp));
    TEST_ASSERT_EQUAL(400, check("{\"medium_pct\":91}", d, next, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Invalid medium battery threshold\"}", resp.c_str());
    TEST_ASSERT_EQUAL(400, check("{\"medium_pct\":20,\"low_pct\":20}", d, next, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Medium battery threshold must be above the low one\"}", resp.c_str());
    TEST_ASSERT_EQUAL(400, check("{\"low_pct\":50}", d, next, resp));   // default medium is 50
    TEST_ASSERT_EQUAL(400, check("{\"full_pct\":79}", d, next, resp));
    TEST_ASSERT_EQUAL(400, check("{\"full_pct\":101}", d, next, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Invalid full battery threshold\"}", resp.c_str());
    TEST_ASSERT_EQUAL(400, check("{\"boot_test\":\"yes\"}", d, next, resp));
    TEST_ASSERT_EQUAL(400, check("{\"states\":{\"alarm\":{\"color2\":\"red\"}}}", d, next, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Invalid color\"}", resp.c_str());
    TEST_ASSERT_EQUAL(400, check("{\"night\":{\"start\":24}}", d, next, resp));
    TEST_ASSERT_EQUAL(400, check("{\"night\":{\"end\":-1}}", d, next, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Invalid night mode hour\"}", resp.c_str());
    TEST_ASSERT_EQUAL(400, check("{\"night\":{\"level\":6}}", d, next, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Invalid night mode level\"}", resp.c_str());
    TEST_ASSERT_EQUAL(400, check("{\"night\":{\"on\":\"yes\"}}", d, next, resp));
}

static int preview(const char* body, const LedSettings& cur, bool& clear, bool& locate, LedState& st,
                   LedStyle& style, String& resp) {
    JsonDocument doc;
    if (deserializeJson(doc, body)) return -1;
    return LedApiJson::checkPreviewBody(doc.as<JsonVariantConst>(), cur, clear, locate, st, style, resp);
}

void test_preview_body(void) {
    bool clear = true, locate = true;
    LedState st = CONNECTING;
    LedStyle style = ledStyle(0, 0, 0, LedPattern::OFF);
    String resp;
    LedSettings cur = ledDefaults();
    cur.styles[LOW_BATTERY] = ledStyleAlt(9, 8, 7, 6, 5, 4, LedPattern::PULSE_SLOW);

    // saved style when nothing is overridden
    TEST_ASSERT_EQUAL(0, preview("{\"state\":\"low_battery\"}", cur, clear, locate, st, style, resp));
    TEST_ASSERT_FALSE(clear);
    TEST_ASSERT_FALSE(locate);
    TEST_ASSERT_EQUAL(LOW_BATTERY, st);
    TEST_ASSERT_EQUAL_UINT8(9, style.r);
    TEST_ASSERT_EQUAL_UINT8(6, style.r2);
    TEST_ASSERT_TRUE(style.pattern == LedPattern::PULSE_SLOW);

    // unsaved colours and pattern from the page
    TEST_ASSERT_EQUAL(0, preview("{\"state\":\"low_battery\",\"color\":\"#102030\",\"color2\":\"#405060\",\"pattern\":\"alternate_fast\"}",
                                 cur, clear, locate, st, style, resp));
    TEST_ASSERT_EQUAL_UINT8(0x10, style.r);
    TEST_ASSERT_EQUAL_UINT8(0x30, style.b);
    TEST_ASSERT_EQUAL_UINT8(0x40, style.r2);
    TEST_ASSERT_EQUAL_UINT8(0x60, style.b2);
    TEST_ASSERT_TRUE(style.pattern == LedPattern::ALTERNATE_FAST);

    // only the colour: the saved pattern and second colour stay
    TEST_ASSERT_EQUAL(0, preview("{\"state\":\"low_battery\",\"color\":\"#102030\"}", cur, clear, locate, st, style, resp));
    TEST_ASSERT_TRUE(style.pattern == LedPattern::PULSE_SLOW);
    TEST_ASSERT_EQUAL_UINT8(6, style.r2);

    TEST_ASSERT_EQUAL(0, preview("{\"state\":\"\"}", cur, clear, locate, st, style, resp));
    TEST_ASSERT_TRUE(clear);

    TEST_ASSERT_EQUAL(400, preview("{\"state\":\"ap_mode\"}", cur, clear, locate, st, style, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Invalid state\"}", resp.c_str());
    TEST_ASSERT_EQUAL(400, preview("{\"state\":5}", cur, clear, locate, st, style, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Invalid request\"}", resp.c_str());
    TEST_ASSERT_EQUAL(400, preview("{\"state\":\"alarm\",\"color\":\"blue\"}", cur, clear, locate, st, style, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Invalid color\"}", resp.c_str());
    TEST_ASSERT_EQUAL(400, preview("{\"state\":\"alarm\",\"color2\":\"blue\"}", cur, clear, locate, st, style, resp));
    TEST_ASSERT_EQUAL(400, preview("{\"state\":\"alarm\",\"pattern\":\"strobe\"}", cur, clear, locate, st, style, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Invalid pattern\"}", resp.c_str());
}

void test_locate_body(void) {
    bool clear = false, locate = false;
    LedState st = ONLINE_FULL;
    LedStyle style = ledStyle(0, 0, 0, LedPattern::OFF);
    String resp;
    const LedSettings cur = ledDefaults();

    TEST_ASSERT_EQUAL(0, preview("{\"locate\":true}", cur, clear, locate, st, style, resp));
    TEST_ASSERT_TRUE(locate);
    TEST_ASSERT_FALSE(clear);
    TEST_ASSERT_EQUAL_UINT8(255, style.r);
    TEST_ASSERT_EQUAL_UINT8(255, style.g);
    TEST_ASSERT_EQUAL_UINT8(255, style.b);
    TEST_ASSERT_TRUE(style.pattern == LedPattern::BLINK_FAST);

    TEST_ASSERT_EQUAL(0, preview("{\"locate\":false}", cur, clear, locate, st, style, resp));
    TEST_ASSERT_TRUE(clear);
    TEST_ASSERT_FALSE(locate);

    TEST_ASSERT_EQUAL(400, preview("{\"locate\":\"yes\"}", cur, clear, locate, st, style, resp));
    TEST_ASSERT_EQUAL_STRING("{\"error\":\"Invalid request\"}", resp.c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_settings_json_lists_the_states_in_page_order);
    RUN_TEST(test_settings_json_has_no_ap_mode_and_all_patterns);
    RUN_TEST(test_settings_json_reports_the_clock_and_night_mode);
    RUN_TEST(test_body_full_update);
    RUN_TEST(test_body_partial_keeps_the_rest);
    RUN_TEST(test_body_reset_restores_the_defaults);
    RUN_TEST(test_a_full_threshold_for_a_lifepo4_battery_is_accepted);
    RUN_TEST(test_body_errors);
    RUN_TEST(test_preview_body);
    RUN_TEST(test_locate_body);
    return UNITY_END();
}
