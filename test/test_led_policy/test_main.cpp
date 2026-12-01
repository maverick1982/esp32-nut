#include <unity.h>
#include "LedPolicy.h"

void setUp(void) {}
void tearDown(void) {}

static LedInputs inputs(const char* status, int pct = -1) {
    LedInputs in;
    in.ap_mode = false;
    in.wifi_connected = true;
    in.ups_connected = true;
    in.data_stale = false;
    in.status = ledFlagsFromStatus(status);
    in.battery_pct = pct;
    return in;
}

// ---- patterns ----

void test_solid_and_off(void) {
    TEST_ASSERT_EQUAL_UINT8(255, ledPatternLevel(LedPattern::SOLID, 0));
    TEST_ASSERT_EQUAL_UINT8(255, ledPatternLevel(LedPattern::SOLID, 123456));
    TEST_ASSERT_EQUAL_UINT8(0, ledPatternLevel(LedPattern::OFF, 0));
    TEST_ASSERT_EQUAL_UINT8(0, ledPatternLevel(LedPattern::OFF, 999));
}

void test_blink_starts_dark_like_the_legacy_patterns(void) {
    TEST_ASSERT_EQUAL_UINT8(0, ledPatternLevel(LedPattern::BLINK_SLOW, 0));
    TEST_ASSERT_EQUAL_UINT8(0, ledPatternLevel(LedPattern::BLINK_SLOW, 499));
    TEST_ASSERT_EQUAL_UINT8(255, ledPatternLevel(LedPattern::BLINK_SLOW, 500));
    TEST_ASSERT_EQUAL_UINT8(0, ledPatternLevel(LedPattern::BLINK_SLOW, 1000));
    TEST_ASSERT_EQUAL_UINT8(0, ledPatternLevel(LedPattern::BLINK_FAST, 61));
    TEST_ASSERT_EQUAL_UINT8(255, ledPatternLevel(LedPattern::BLINK_FAST, 62));
    TEST_ASSERT_EQUAL_UINT8(0, ledPatternLevel(LedPattern::BLINK_FAST, 125));
}

void test_heartbeat_flashes_for_100ms_every_5s(void) {
    TEST_ASSERT_EQUAL_UINT8(0, ledPatternLevel(LedPattern::HEARTBEAT, 0));
    TEST_ASSERT_EQUAL_UINT8(0, ledPatternLevel(LedPattern::HEARTBEAT, 4999));
    TEST_ASSERT_EQUAL_UINT8(255, ledPatternLevel(LedPattern::HEARTBEAT, 5000));
    TEST_ASSERT_EQUAL_UINT8(255, ledPatternLevel(LedPattern::HEARTBEAT, 5099));
    TEST_ASSERT_EQUAL_UINT8(0, ledPatternLevel(LedPattern::HEARTBEAT, 5100));
}

void test_pulse_rises_to_the_peak_and_falls_back(void) {
    TEST_ASSERT_EQUAL_UINT8(0, ledPatternLevel(LedPattern::PULSE_SLOW, 0));
    TEST_ASSERT_EQUAL_UINT8(255, ledPatternLevel(LedPattern::PULSE_SLOW, 1500));
    TEST_ASSERT_EQUAL_UINT8(0, ledPatternLevel(LedPattern::PULSE_SLOW, 3000));
    TEST_ASSERT_TRUE(ledPatternLevel(LedPattern::PULSE_SLOW, 750) < ledPatternLevel(LedPattern::PULSE_SLOW, 1200));
    TEST_ASSERT_TRUE(ledPatternLevel(LedPattern::PULSE_SLOW, 2250) < ledPatternLevel(LedPattern::PULSE_SLOW, 1800));
    TEST_ASSERT_EQUAL_UINT8(255, ledPatternLevel(LedPattern::PULSE_FAST, 400));
    TEST_ASSERT_EQUAL_UINT8(0, ledPatternLevel(LedPattern::PULSE_FAST, 800));
}

void test_alternate_patterns_never_go_dark(void) {
    TEST_ASSERT_EQUAL_UINT8(255, ledPatternLevel(LedPattern::ALTERNATE_SLOW, 0));
    TEST_ASSERT_EQUAL_UINT8(255, ledPatternLevel(LedPattern::ALTERNATE_SLOW, 1500));
    TEST_ASSERT_EQUAL_UINT8(255, ledPatternLevel(LedPattern::ALTERNATE_FAST, 300));
}

void test_alternate_starts_with_the_first_colour(void) {
    TEST_ASSERT_FALSE(ledPatternSecondColor(LedPattern::ALTERNATE_SLOW, 0));
    TEST_ASSERT_FALSE(ledPatternSecondColor(LedPattern::ALTERNATE_SLOW, 999));
    TEST_ASSERT_TRUE(ledPatternSecondColor(LedPattern::ALTERNATE_SLOW, 1000));
    TEST_ASSERT_TRUE(ledPatternSecondColor(LedPattern::ALTERNATE_SLOW, 1999));
    TEST_ASSERT_FALSE(ledPatternSecondColor(LedPattern::ALTERNATE_SLOW, 2000));
    TEST_ASSERT_FALSE(ledPatternSecondColor(LedPattern::ALTERNATE_FAST, 249));
    TEST_ASSERT_TRUE(ledPatternSecondColor(LedPattern::ALTERNATE_FAST, 250));
    TEST_ASSERT_FALSE(ledPatternSecondColor(LedPattern::ALTERNATE_FAST, 500));
    // the other patterns never use the second colour
    TEST_ASSERT_FALSE(ledPatternSecondColor(LedPattern::BLINK_SLOW, 700));
    TEST_ASSERT_FALSE(ledPatternSecondColor(LedPattern::SOLID, 1500));
}

// ---- state computation ----

void test_access_point_wins_over_everything(void) {
    LedInputs in = inputs("OB LB", 5);
    in.ap_mode = true;
    in.wifi_connected = false;
    TEST_ASSERT_EQUAL(AP_MODE, ledComputeState(in, ledDefaults()));
}

void test_legacy_states_without_the_ups_status(void) {
    const LedSettings cfg = ledDefaults();
    LedInputs in = inputs("OL");
    in.wifi_connected = false;
    TEST_ASSERT_EQUAL(CONNECTING, ledComputeState(in, cfg));
    in = inputs("OL");
    in.ups_connected = false;
    TEST_ASSERT_EQUAL(ERROR, ledComputeState(in, cfg));
    in = inputs("OL", 100);
    in.data_stale = true;
    TEST_ASSERT_EQUAL(DATA_STALE, ledComputeState(in, cfg));
}

void test_online_full_and_charging_by_percentage(void) {
    const LedSettings cfg = ledDefaults();  // full at 95
    TEST_ASSERT_EQUAL(ONLINE_FULL, ledComputeState(inputs("OL", 100), cfg));
    TEST_ASSERT_EQUAL(ONLINE_FULL, ledComputeState(inputs("OL", 95), cfg));
    TEST_ASSERT_EQUAL(ONLINE_CHARGING, ledComputeState(inputs("OL CHRG", 94), cfg));
    TEST_ASSERT_EQUAL(ONLINE_CHARGING, ledComputeState(inputs("OL", 60), cfg));
}

void test_lifepo4_battery_at_97_or_98_percent_counts_as_full_by_default(void) {
    const LedSettings cfg = ledDefaults();
    TEST_ASSERT_EQUAL(ONLINE_FULL, ledComputeState(inputs("OL", 97), cfg));
    TEST_ASSERT_EQUAL(ONLINE_FULL, ledComputeState(inputs("OL", 98), cfg));
    TEST_ASSERT_EQUAL(ONLINE_FULL, ledComputeState(inputs("OL CHRG", 98), cfg));
}

void test_online_charging_by_token_without_percentage(void) {
    const LedSettings cfg = ledDefaults();
    TEST_ASSERT_EQUAL(ONLINE_CHARGING, ledComputeState(inputs("OL CHRG", -1), cfg));
    TEST_ASSERT_EQUAL(ONLINE_FULL, ledComputeState(inputs("OL", -1), cfg));
}

void test_full_threshold_is_the_users(void) {
    LedSettings cfg = ledDefaults();
    cfg.full_pct = 80;
    TEST_ASSERT_EQUAL(ONLINE_FULL, ledComputeState(inputs("OL CHRG", 85), cfg));
    TEST_ASSERT_EQUAL(ONLINE_CHARGING, ledComputeState(inputs("OL CHRG", 79), cfg));
    cfg.full_pct = 99;
    TEST_ASSERT_EQUAL(ONLINE_CHARGING, ledComputeState(inputs("OL", 98), cfg));
}

void test_on_battery_has_three_charge_levels(void) {
    const LedSettings cfg = ledDefaults();  // low 20, medium 50
    TEST_ASSERT_EQUAL(ON_BATTERY, ledComputeState(inputs("OB DISCHRG", 100), cfg));
    TEST_ASSERT_EQUAL(ON_BATTERY, ledComputeState(inputs("OB DISCHRG", 50), cfg));
    TEST_ASSERT_EQUAL(ON_BATTERY_MEDIUM, ledComputeState(inputs("OB DISCHRG", 49), cfg));
    TEST_ASSERT_EQUAL(ON_BATTERY_MEDIUM, ledComputeState(inputs("OB DISCHRG", 21), cfg));
    TEST_ASSERT_EQUAL(LOW_BATTERY, ledComputeState(inputs("OB DISCHRG", 20), cfg));
    TEST_ASSERT_EQUAL(LOW_BATTERY, ledComputeState(inputs("OB DISCHRG", 3), cfg));
}

void test_low_battery_flag_wins_whatever_the_percentage(void) {
    const LedSettings cfg = ledDefaults();
    TEST_ASSERT_EQUAL(LOW_BATTERY, ledComputeState(inputs("OB DISCHRG LB", 80), cfg));
    TEST_ASSERT_EQUAL(LOW_BATTERY, ledComputeState(inputs("OB LB", -1), cfg));
}

void test_on_battery_without_percentage_is_the_good_level(void) {
    TEST_ASSERT_EQUAL(ON_BATTERY, ledComputeState(inputs("OB", -1), ledDefaults()));
}

void test_battery_thresholds_are_the_users(void) {
    LedSettings cfg = ledDefaults();
    cfg.low_pct = 40;
    cfg.medium_pct = 70;
    TEST_ASSERT_EQUAL(LOW_BATTERY, ledComputeState(inputs("OB", 35), cfg));
    TEST_ASSERT_EQUAL(ON_BATTERY_MEDIUM, ledComputeState(inputs("OB", 41), cfg));
    TEST_ASSERT_EQUAL(ON_BATTERY_MEDIUM, ledComputeState(inputs("OB", 69), cfg));
    TEST_ASSERT_EQUAL(ON_BATTERY, ledComputeState(inputs("OB", 70), cfg));
}

void test_alarm_tokens(void) {
    const LedSettings cfg = ledDefaults();
    TEST_ASSERT_EQUAL(UPS_ALARM, ledComputeState(inputs("OL OVER", 100), cfg));
    TEST_ASSERT_EQUAL(UPS_ALARM, ledComputeState(inputs("OL RB", 100), cfg));
    TEST_ASSERT_EQUAL(UPS_ALARM, ledComputeState(inputs("OL ALARM", 100), cfg));
}

void test_on_battery_has_priority_over_alarms(void) {
    TEST_ASSERT_EQUAL(ON_BATTERY, ledComputeState(inputs("OB RB", 80), ledDefaults()));
}

void test_unknown_status_keeps_the_operational_state(void) {
    const LedSettings cfg = ledDefaults();
    TEST_ASSERT_EQUAL(OPERATIONAL, ledComputeState(inputs("", -1), cfg));
    TEST_ASSERT_EQUAL(OPERATIONAL, ledComputeState(inputs("UNKNOWN", 50), cfg));
    TEST_ASSERT_EQUAL(OPERATIONAL, ledComputeState(inputs(nullptr, -1), cfg));
}

void test_flags_from_a_status_string(void) {
    TEST_ASSERT_EQUAL_UINT8(LED_UPS_OL | LED_UPS_CHRG, ledFlagsFromStatus("OL CHRG"));
    TEST_ASSERT_EQUAL_UINT8(LED_UPS_OB | LED_UPS_LB, ledFlagsFromStatus("OB DISCHRG LB"));
    TEST_ASSERT_EQUAL_UINT8(LED_UPS_OL | LED_UPS_RB | LED_UPS_OVER | LED_UPS_ALARM, ledFlagsFromStatus("OL RB OVER ALARM"));
    TEST_ASSERT_EQUAL_UINT8(0, ledFlagsFromStatus(""));
    TEST_ASSERT_EQUAL_UINT8(0, ledFlagsFromStatus(nullptr));
    TEST_ASSERT_EQUAL_UINT8(0, ledFlagsFromStatus("Unknown"));
    TEST_ASSERT_EQUAL_UINT8(0, ledFlagsFromStatus("OLX"));          // exact tokens only
}

void test_state_from_flags_without_any_string(void) {
    LedInputs in = inputs("", 50);
    in.status = LED_UPS_OB;
    TEST_ASSERT_EQUAL(ON_BATTERY, ledComputeState(in, ledDefaults()));
    in.status = LED_UPS_OB | LED_UPS_LB;
    TEST_ASSERT_EQUAL(LOW_BATTERY, ledComputeState(in, ledDefaults()));
    in.status = LED_UPS_OL | LED_UPS_CHRG;
    in.battery_pct = -1;
    TEST_ASSERT_EQUAL(ONLINE_CHARGING, ledComputeState(in, ledDefaults()));
    in.status = LED_UPS_OL | LED_UPS_ALARM;
    TEST_ASSERT_EQUAL(UPS_ALARM, ledComputeState(in, ledDefaults()));
    in.status = 0;
    TEST_ASSERT_EQUAL(OPERATIONAL, ledComputeState(in, ledDefaults()));
}

void test_token_match_is_exact(void) {
    TEST_ASSERT_TRUE(ledHasToken("OL CHRG", "OL"));
    TEST_ASSERT_TRUE(ledHasToken("  CAL   OL  ", "OL"));
    TEST_ASSERT_FALSE(ledHasToken("OLX", "OL"));
    TEST_ASSERT_FALSE(ledHasToken("XOL", "OL"));
    TEST_ASSERT_FALSE(ledHasToken("", "OL"));
    TEST_ASSERT_FALSE(ledHasToken(nullptr, "OL"));
}

// ---- settings ----

void test_defaults_keep_the_legacy_look(void) {
    const LedSettings d = ledDefaults();
    TEST_ASSERT_EQUAL_UINT8(255, d.styles[CONNECTING].r);
    TEST_ASSERT_EQUAL_UINT8(255, d.styles[CONNECTING].g);
    TEST_ASSERT_EQUAL_UINT8(0, d.styles[CONNECTING].b);
    TEST_ASSERT_TRUE(d.styles[CONNECTING].pattern == LedPattern::BLINK_SLOW);
    TEST_ASSERT_TRUE(d.styles[ERROR].pattern == LedPattern::BLINK_FAST);
    TEST_ASSERT_TRUE(d.styles[OPERATIONAL].pattern == LedPattern::HEARTBEAT);
    TEST_ASSERT_EQUAL_UINT8(20, d.low_pct);
    TEST_ASSERT_EQUAL_UINT8(50, d.medium_pct);
    TEST_ASSERT_EQUAL_UINT8(95, d.full_pct);
    TEST_ASSERT_FALSE(d.night_on);
    TEST_ASSERT_FALSE(d.boot_test);   // opt-in
}

void test_on_battery_defaults_alternate_orange_with_the_charge_colour(void) {
    const LedSettings d = ledDefaults();
    // good: orange / green
    TEST_ASSERT_TRUE(d.styles[ON_BATTERY].pattern == LedPattern::ALTERNATE_SLOW);
    TEST_ASSERT_EQUAL_UINT8(255, d.styles[ON_BATTERY].r);
    TEST_ASSERT_EQUAL_UINT8(100, d.styles[ON_BATTERY].g);
    TEST_ASSERT_EQUAL_UINT8(0, d.styles[ON_BATTERY].r2);
    TEST_ASSERT_EQUAL_UINT8(255, d.styles[ON_BATTERY].g2);
    // medium: orange / yellow
    TEST_ASSERT_TRUE(d.styles[ON_BATTERY_MEDIUM].pattern == LedPattern::ALTERNATE_SLOW);
    TEST_ASSERT_EQUAL_UINT8(255, d.styles[ON_BATTERY_MEDIUM].r2);
    TEST_ASSERT_EQUAL_UINT8(220, d.styles[ON_BATTERY_MEDIUM].g2);
    // low: orange / red, faster
    TEST_ASSERT_TRUE(d.styles[LOW_BATTERY].pattern == LedPattern::ALTERNATE_FAST);
    TEST_ASSERT_EQUAL_UINT8(255, d.styles[LOW_BATTERY].r2);
    TEST_ASSERT_EQUAL_UINT8(0, d.styles[LOW_BATTERY].g2);
}

void test_operational_follows_online_full(void) {
    LedSettings s = ledDefaults();
    s.styles[ONLINE_FULL] = ledStyle(1, 2, 3, LedPattern::SOLID);
    TEST_ASSERT_EQUAL_UINT8(1, ledStyleFor(s, OPERATIONAL).r);
    TEST_ASSERT_EQUAL_UINT8(2, ledStyleFor(s, OPERATIONAL).g);
}

void test_sanitize_repairs_out_of_range_values(void) {
    LedSettings s = ledDefaults();
    s.styles[ON_BATTERY].pattern = (LedPattern)200;
    s.styles[AP_MODE] = ledStyle(9, 9, 9, LedPattern::OFF);
    s.low_pct = 2;
    s.medium_pct = 5;
    s.full_pct = 50;
    s.night_start = 30;
    s.night_end = 24;
    s.night_level = 9;
    const LedSettings r = ledSanitize(s);
    const LedSettings d = ledDefaults();
    TEST_ASSERT_TRUE(r.styles[ON_BATTERY].pattern == d.styles[ON_BATTERY].pattern);
    TEST_ASSERT_EQUAL_UINT8(0, r.styles[AP_MODE].r);
    TEST_ASSERT_TRUE(r.styles[AP_MODE].pattern == LedPattern::SOLID);
    TEST_ASSERT_EQUAL_UINT8(d.low_pct, r.low_pct);
    TEST_ASSERT_EQUAL_UINT8(d.medium_pct, r.medium_pct);
    TEST_ASSERT_EQUAL_UINT8(d.full_pct, r.full_pct);
    TEST_ASSERT_EQUAL_UINT8(d.night_start, r.night_start);
    TEST_ASSERT_EQUAL_UINT8(d.night_end, r.night_end);
    TEST_ASSERT_EQUAL_UINT8(d.night_level, r.night_level);
}

void test_sanitize_keeps_medium_above_low(void) {
    LedSettings s = ledDefaults();
    s.low_pct = 50;
    s.medium_pct = 50;   // equal: not above
    TEST_ASSERT_EQUAL_UINT8(55, ledSanitize(s).medium_pct);
    s.low_pct = 40;
    s.medium_pct = 30;   // below low
    TEST_ASSERT_EQUAL_UINT8(45, ledSanitize(s).medium_pct);
    s.low_pct = 20;
    s.medium_pct = 60;   // fine
    TEST_ASSERT_EQUAL_UINT8(60, ledSanitize(s).medium_pct);
}

void test_blob_round_trip(void) {
    LedSettings s = ledDefaults();
    s.styles[LOW_BATTERY] = ledStyleAlt(10, 20, 30, 40, 50, 60, LedPattern::ALTERNATE_FAST);
    s.low_pct = 35;
    s.medium_pct = 65;
    s.full_pct = 92;
    s.night_on = true;
    s.night_start = 21;
    s.night_end = 7;
    s.night_level = 0;
    s.boot_test = false;
    uint8_t buf[LED_BLOB_SIZE];
    TEST_ASSERT_EQUAL_UINT32(LED_BLOB_SIZE, ledSerialize(s, buf));
    LedSettings back = ledDefaults();
    TEST_ASSERT_TRUE(ledDeserialize(buf, LED_BLOB_SIZE, back));
    TEST_ASSERT_EQUAL_UINT8(10, back.styles[LOW_BATTERY].r);
    TEST_ASSERT_EQUAL_UINT8(30, back.styles[LOW_BATTERY].b);
    TEST_ASSERT_EQUAL_UINT8(40, back.styles[LOW_BATTERY].r2);
    TEST_ASSERT_EQUAL_UINT8(60, back.styles[LOW_BATTERY].b2);
    TEST_ASSERT_TRUE(back.styles[LOW_BATTERY].pattern == LedPattern::ALTERNATE_FAST);
    TEST_ASSERT_EQUAL_UINT8(35, back.low_pct);
    TEST_ASSERT_EQUAL_UINT8(65, back.medium_pct);
    TEST_ASSERT_EQUAL_UINT8(92, back.full_pct);
    TEST_ASSERT_TRUE(back.night_on);
    TEST_ASSERT_EQUAL_UINT8(21, back.night_start);
    TEST_ASSERT_EQUAL_UINT8(7, back.night_end);
    TEST_ASSERT_EQUAL_UINT8(0, back.night_level);
    TEST_ASSERT_FALSE(back.boot_test);
}

void test_blob_with_wrong_size_or_version_is_rejected(void) {
    uint8_t buf[LED_BLOB_SIZE];
    ledSerialize(ledDefaults(), buf);
    LedSettings out = ledDefaults();
    TEST_ASSERT_FALSE(ledDeserialize(buf, LED_BLOB_SIZE - 1, out));
    TEST_ASSERT_FALSE(ledDeserialize(nullptr, LED_BLOB_SIZE, out));
    buf[0] = 1;   // the first layout (10 states, 4 bytes each) is not read: defaults instead
    TEST_ASSERT_FALSE(ledDeserialize(buf, LED_BLOB_SIZE, out));
}

void test_blob_with_corrupted_values_is_sanitized(void) {
    uint8_t buf[LED_BLOB_SIZE];
    ledSerialize(ledDefaults(), buf);
    buf[1 + 7 * ON_BATTERY + 6] = 250;       // pattern out of range
    buf[LED_BLOB_SIZE - 8] = 1;              // low_pct out of range
    LedSettings out;
    TEST_ASSERT_TRUE(ledDeserialize(buf, LED_BLOB_SIZE, out));
    TEST_ASSERT_TRUE(out.styles[ON_BATTERY].pattern == ledDefaults().styles[ON_BATTERY].pattern);
    TEST_ASSERT_EQUAL_UINT8(20, out.low_pct);
}

// ---- night mode ----

void test_night_window_same_day_and_across_midnight(void) {
    LedSettings s = ledDefaults();
    s.night_on = true;
    s.night_start = 22;
    s.night_end = 6;
    TEST_ASSERT_TRUE(ledNightActive(s, 22));
    TEST_ASSERT_TRUE(ledNightActive(s, 23));
    TEST_ASSERT_TRUE(ledNightActive(s, 0));
    TEST_ASSERT_TRUE(ledNightActive(s, 5));
    TEST_ASSERT_FALSE(ledNightActive(s, 6));
    TEST_ASSERT_FALSE(ledNightActive(s, 12));
    TEST_ASSERT_FALSE(ledNightActive(s, 21));
    s.night_start = 13;
    s.night_end = 15;
    TEST_ASSERT_TRUE(ledNightActive(s, 13));
    TEST_ASSERT_TRUE(ledNightActive(s, 14));
    TEST_ASSERT_FALSE(ledNightActive(s, 15));
    TEST_ASSERT_FALSE(ledNightActive(s, 2));
}

// Night mode only looks at the hour, never at when it was switched on or when the board
// started: enabling it at 22:30, or rebooting at 23:10, gives the same answer as before 22:00
void test_night_depends_only_on_the_hour(void) {
    LedSettings s = ledDefaults();
    s.night_on = true;
    s.night_start = 22;
    s.night_end = 6;
    for (int h = 0; h < 24; h++) {
        const bool expected = (h >= 22 || h < 6);
        TEST_ASSERT_TRUE(ledNightActive(s, h) == expected);
        TEST_ASSERT_TRUE(ledNightActive(s, h) == expected);   // same answer on every call
    }
}

void test_night_is_off_when_disabled_or_without_time(void) {
    LedSettings s = ledDefaults();
    s.night_start = 22;
    s.night_end = 6;
    s.night_on = false;
    TEST_ASSERT_FALSE(ledNightActive(s, 23));
    s.night_on = true;
    TEST_ASSERT_FALSE(ledNightActive(s, -1));
    s.night_start = 8;
    s.night_end = 8;
    TEST_ASSERT_FALSE(ledNightActive(s, 8));
}

// ---- names ----

void test_state_and_pattern_keys(void) {
    LedState st;
    TEST_ASSERT_TRUE(ledStateFromKey("on_battery", st));
    TEST_ASSERT_EQUAL(ON_BATTERY, st);
    TEST_ASSERT_TRUE(ledStateFromKey("on_battery_medium", st));
    TEST_ASSERT_EQUAL(ON_BATTERY_MEDIUM, st);
    TEST_ASSERT_TRUE(ledStateFromKey("alarm", st));
    TEST_ASSERT_EQUAL(UPS_ALARM, st);
    TEST_ASSERT_FALSE(ledStateFromKey("ap_mode", st));   // fixed, not customizable
    TEST_ASSERT_FALSE(ledStateFromKey("nope", st));
    TEST_ASSERT_FALSE(ledStateFromKey(nullptr, st));
    LedPattern p;
    TEST_ASSERT_TRUE(ledPatternFromKey("pulse_fast", p));
    TEST_ASSERT_TRUE(p == LedPattern::PULSE_FAST);
    TEST_ASSERT_TRUE(ledPatternFromKey("alternate_fast", p));
    TEST_ASSERT_TRUE(p == LedPattern::ALTERNATE_FAST);
    TEST_ASSERT_FALSE(ledPatternFromKey("strobe", p));
    TEST_ASSERT_EQUAL_STRING("heartbeat", ledPatternKey(LedPattern::HEARTBEAT));
    TEST_ASSERT_EQUAL_UINT32((size_t)LedPattern::COUNT, LED_PATTERN_KEY_COUNT);
    for (size_t i = 0; i < LED_PATTERN_KEY_COUNT; i++) {
        LedPattern q;
        TEST_ASSERT_TRUE(ledPatternFromKey(LED_PATTERN_KEYS[i], q));
        TEST_ASSERT_EQUAL_STRING(LED_PATTERN_KEYS[i], ledPatternKey(q));
    }
}

void test_every_config_state_has_a_distinct_key_and_a_style(void) {
    const LedSettings d = ledDefaults();
    for (size_t i = 0; i < LED_CONFIG_STATE_COUNT; i++) {
        TEST_ASSERT_TRUE(LED_CONFIG_STATES[i].state < LED_STATE_COUNT);
        TEST_ASSERT_TRUE((uint8_t)d.styles[LED_CONFIG_STATES[i].state].pattern < (uint8_t)LedPattern::COUNT);
        for (size_t j = i + 1; j < LED_CONFIG_STATE_COUNT; j++) {
            TEST_ASSERT_TRUE(strcmp(LED_CONFIG_STATES[i].key, LED_CONFIG_STATES[j].key) != 0);
            TEST_ASSERT_TRUE(LED_CONFIG_STATES[i].state != LED_CONFIG_STATES[j].state);
        }
    }
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_solid_and_off);
    RUN_TEST(test_blink_starts_dark_like_the_legacy_patterns);
    RUN_TEST(test_heartbeat_flashes_for_100ms_every_5s);
    RUN_TEST(test_pulse_rises_to_the_peak_and_falls_back);
    RUN_TEST(test_alternate_patterns_never_go_dark);
    RUN_TEST(test_alternate_starts_with_the_first_colour);
    RUN_TEST(test_access_point_wins_over_everything);
    RUN_TEST(test_legacy_states_without_the_ups_status);
    RUN_TEST(test_online_full_and_charging_by_percentage);
    RUN_TEST(test_lifepo4_battery_at_97_or_98_percent_counts_as_full_by_default);
    RUN_TEST(test_online_charging_by_token_without_percentage);
    RUN_TEST(test_full_threshold_is_the_users);
    RUN_TEST(test_on_battery_has_three_charge_levels);
    RUN_TEST(test_low_battery_flag_wins_whatever_the_percentage);
    RUN_TEST(test_on_battery_without_percentage_is_the_good_level);
    RUN_TEST(test_battery_thresholds_are_the_users);
    RUN_TEST(test_alarm_tokens);
    RUN_TEST(test_on_battery_has_priority_over_alarms);
    RUN_TEST(test_unknown_status_keeps_the_operational_state);
    RUN_TEST(test_token_match_is_exact);
    RUN_TEST(test_flags_from_a_status_string);
    RUN_TEST(test_state_from_flags_without_any_string);
    RUN_TEST(test_defaults_keep_the_legacy_look);
    RUN_TEST(test_on_battery_defaults_alternate_orange_with_the_charge_colour);
    RUN_TEST(test_operational_follows_online_full);
    RUN_TEST(test_sanitize_repairs_out_of_range_values);
    RUN_TEST(test_sanitize_keeps_medium_above_low);
    RUN_TEST(test_blob_round_trip);
    RUN_TEST(test_blob_with_wrong_size_or_version_is_rejected);
    RUN_TEST(test_blob_with_corrupted_values_is_sanitized);
    RUN_TEST(test_night_window_same_day_and_across_midnight);
    RUN_TEST(test_night_depends_only_on_the_hour);
    RUN_TEST(test_night_is_off_when_disabled_or_without_time);
    RUN_TEST(test_state_and_pattern_keys);
    RUN_TEST(test_every_config_state_has_a_distinct_key_and_a_style);
    return UNITY_END();
}
