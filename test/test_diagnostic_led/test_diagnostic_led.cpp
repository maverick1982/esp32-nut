/**
 * test_diagnostic_led.cpp
 *
 * Test unitari per la macchina a stati DiagnosticLED.
 * Eseguiti su hardware ESP32-S3 — usano le funzioni reali di Arduino.
 */

#include <Arduino.h>
#include <unity.h>
#include "DiagnosticLED.h"
#include "board/board.h"

// Rimuoviamo le macro problematiche da DiagnosticLED.h
#undef COLOR_CONNECTING
#undef COLOR_OPERATIONAL
#undef COLOR_ERROR
#undef COLOR_OFF

// Colori attesi (devono combaciare con DiagnosticLED.cpp)
#define TEST_COLOR_CONNECTING Adafruit_NeoPixel::Color(255, 255, 0)
#define TEST_COLOR_OPERATIONAL Adafruit_NeoPixel::Color(0, 255, 0)
#define TEST_COLOR_ERROR Adafruit_NeoPixel::Color(255, 0, 0)
#define TEST_COLOR_AP_MODE_BLUE Adafruit_NeoPixel::Color(0, 0, 255)
#define TEST_COLOR_AP_MODE_RED Adafruit_NeoPixel::Color(255, 0, 0)
#define TEST_COLOR_OFF 0

// Istanza globale del LED diagnostico usata in tutti i test
DiagnosticLED led;

void setUp(void) {
    // Reinizializza il LED prima di ogni test per garantire isolamento (pin dal profilo, US-090)
    led.begin(board().led.pin, board().led.power_pin);
}

void tearDown(void) {
    // Back to the defaults of what the customization tests change (begin() keeps them)
    led.clearPreview();
    led.setNight(false, 0);
    led.setUserEnabled(true);
    led.setStyles(ledDefaults().styles);
    // Spegni il LED a fine test per lasciare lo stato pulito
    led.setState(CONNECTING); // Questo imposta COLOR_OFF
}

// ---------------------------------------------------------------------------
// 1. Stato iniziale: dopo begin(), lo stato deve essere CONNECTING
// ---------------------------------------------------------------------------
void test_initial_state_is_connecting(void) {
    // begin() viene già chiamato in setUp()
    TEST_ASSERT_EQUAL(CONNECTING, led.getState());
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, led.getCurrentColor());
}

// ---------------------------------------------------------------------------
// 2. Transizioni di stato: setState() cambia lo stato, getState() lo riflette
// ---------------------------------------------------------------------------
void test_setState_changes_state(void) {
    // Transizione da CONNECTING (default) a OPERATIONAL
    led.setState(OPERATIONAL);
    TEST_ASSERT_EQUAL(OPERATIONAL, led.getState());

    // Transizione da OPERATIONAL a ERROR
    led.setState(ERROR);
    TEST_ASSERT_EQUAL(ERROR, led.getState());

    // Transizione da ERROR a CONNECTING
    led.setState(CONNECTING);
    TEST_ASSERT_EQUAL(CONNECTING, led.getState());

    // Transizione a AP_MODE
    led.setState(AP_MODE);
    TEST_ASSERT_EQUAL(AP_MODE, led.getState());
}

// ---------------------------------------------------------------------------
// 3. Pattern OPERATIONAL: Flash verde 200ms, spento 4000ms
// ---------------------------------------------------------------------------
void test_operational_blink_asymmetric(void) {
    led.setState(OPERATIONAL);
    led.update();

    // Subito dopo update, il LED deve essere spento (5000ms off)
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, led.getCurrentColor());

    // Aspetta meno di 5000ms
    delay(4900);
    led.update();
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, led.getCurrentColor());

    // Supera i 5000ms
    delay(150);
    led.update();
    TEST_ASSERT_EQUAL(TEST_COLOR_OPERATIONAL, led.getCurrentColor());

    // Aspetta meno di 100ms
    delay(50);
    led.update();
    TEST_ASSERT_EQUAL(TEST_COLOR_OPERATIONAL, led.getCurrentColor());

    // Supera i 100ms
    delay(100);
    led.update();
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, led.getCurrentColor());
}

// ---------------------------------------------------------------------------
// 3b. Pattern AP_MODE: 4s animazione (blu/rosso), 4s spento
// ---------------------------------------------------------------------------
void test_ap_mode_animation(void) {
    led.setState(AP_MODE);
    led.update();

    // Subito all'inizio, phase è ~0, quindi colore blu
    TEST_ASSERT_EQUAL(TEST_COLOR_AP_MODE_BLUE, led.getCurrentColor());

    // Delay per cambiare fase a rosso (> 125ms)
    delay(150);
    led.update();
    TEST_ASSERT_EQUAL(TEST_COLOR_AP_MODE_RED, led.getCurrentColor());

    // Delay per superare i 4000ms e verificare lo spegnimento
    delay(4000);
    led.update();
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, led.getCurrentColor());
}

// ---------------------------------------------------------------------------
// 4. Pattern CONNECTING: lampeggio lento giallo
// ---------------------------------------------------------------------------
void test_connecting_blink_slow(void) {
    led.setState(CONNECTING);

    // Subito dopo setState il LED è spento
    led.update();
    uint32_t initialState = led.getCurrentColor();
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, initialState);

    // Attendi meno dell'intervallo di toggle (500ms) — il LED non deve cambiare
    delay(100);
    led.update();
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, led.getCurrentColor());

    // Attendi fino a superare l'intervallo di toggle (~500ms totali)
    delay(450);  // 100 + 450 = 550ms > 500ms
    led.update();
    uint32_t afterFirstToggle = led.getCurrentColor();

    // Lo stato del LED deve essere cambiato (toggle avvenuto)
    TEST_ASSERT_EQUAL(TEST_COLOR_CONNECTING, afterFirstToggle);

    // Attendi un altro intervallo per verificare il secondo toggle
    delay(550);
    led.update();
    uint32_t afterSecondToggle = led.getCurrentColor();

    // Deve essere tornato allo stato iniziale (Nero)
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, afterSecondToggle);
}

// ---------------------------------------------------------------------------
// 5. Pattern ERROR: lampeggio veloce rosso
// ---------------------------------------------------------------------------
void test_error_blink_fast(void) {
    led.setState(ERROR);

    // Subito dopo setState il LED è spento
    led.update();
    uint32_t initialState = led.getCurrentColor();
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, initialState);

    // Attendi meno dell'intervallo di toggle (62ms) — il LED non deve cambiare
    delay(30);
    led.update();
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, led.getCurrentColor());

    // Attendi fino a superare l'intervallo di toggle (~62ms totali)
    delay(50);  // 30 + 50 = 80ms > 62ms
    led.update();
    uint32_t afterFirstToggle = led.getCurrentColor();

    // Lo stato del LED deve essere cambiato (toggle avvenuto)
    TEST_ASSERT_EQUAL(TEST_COLOR_ERROR, afterFirstToggle);

    // Attendi un altro intervallo per verificare il secondo toggle
    delay(80);
    led.update();
    uint32_t afterSecondToggle = led.getCurrentColor();

    // Deve essere tornato allo stato iniziale
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, afterSecondToggle);
}

// ---------------------------------------------------------------------------
// 6. Bonus: setState() con lo stesso stato non resetta il pattern
// ---------------------------------------------------------------------------
void test_setState_same_state_is_noop(void) {
    led.setState(OPERATIONAL);
    led.update();
    // Aspetta per superare i 5000ms ed accendere il LED
    delay(5050);
    led.update();
    TEST_ASSERT_EQUAL(TEST_COLOR_OPERATIONAL, led.getCurrentColor());

    // Richiamare setState con lo stesso valore non deve spegnere il LED o resettare il timer
    led.setState(OPERATIONAL);
    TEST_ASSERT_EQUAL(TEST_COLOR_OPERATIONAL, led.getCurrentColor());
    TEST_ASSERT_EQUAL(OPERATIONAL, led.getState());
}

// ---------------------------------------------------------------------------
// 7. Bonus: transizione da OPERATIONAL a CONNECTING spegne il LED
// ---------------------------------------------------------------------------
void test_transition_from_operational_resets_led(void) {
    led.setState(OPERATIONAL);
    led.update();
    // Accendi il LED
    delay(5050);
    led.update();
    TEST_ASSERT_EQUAL(TEST_COLOR_OPERATIONAL, led.getCurrentColor());

    // Passaggio a CONNECTING deve spegnere il LED
    led.setState(CONNECTING);
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, led.getCurrentColor());
    TEST_ASSERT_EQUAL(CONNECTING, led.getState());
}

// ---------------------------------------------------------------------------
// LED customization: states that show the UPS status, user styles, preview, night mode
// ---------------------------------------------------------------------------
#define C(r, g, b) Adafruit_NeoPixel::Color(r, g, b)

// 8. Default style of each UPS-status state, at the start and after the pattern changes
void test_ups_states_default_styles(void) {
    // On mains, charging: slow pulse, at its peak (1.5 s) it is full green
    led.setState(ONLINE_CHARGING);
    delay(1500);
    led.update();
    TEST_ASSERT_EQUAL(C(0, 255, 0), led.getCurrentColor());

    // On battery, good charge: orange, then green after 1 s (alternating slowly)
    led.setState(ON_BATTERY);
    led.update();
    TEST_ASSERT_EQUAL(C(255, 100, 0), led.getCurrentColor());
    delay(1050);
    led.update();
    TEST_ASSERT_EQUAL(C(0, 255, 0), led.getCurrentColor());

    // On battery, medium charge: orange, then yellow
    led.setState(ON_BATTERY_MEDIUM);
    led.update();
    TEST_ASSERT_EQUAL(C(255, 100, 0), led.getCurrentColor());
    delay(1050);
    led.update();
    TEST_ASSERT_EQUAL(C(255, 220, 0), led.getCurrentColor());

    // On battery, low charge: orange, then red after 250 ms (alternating fast)
    led.setState(LOW_BATTERY);
    led.update();
    TEST_ASSERT_EQUAL(C(255, 100, 0), led.getCurrentColor());
    delay(260);
    led.update();
    TEST_ASSERT_EQUAL(C(255, 0, 0), led.getCurrentColor());

    // Alarm: purple, fast blink (dark first, lit after 62 ms)
    led.setState(UPS_ALARM);
    led.update();
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, led.getCurrentColor());
    delay(70);
    led.update();
    TEST_ASSERT_EQUAL(C(160, 0, 255), led.getCurrentColor());

    // UPS connected but not answering: cyan, slow blink
    led.setState(DATA_STALE);
    delay(550);
    led.update();
    TEST_ASSERT_EQUAL(C(0, 200, 255), led.getCurrentColor());
}

// 9. OPERATIONAL (UPS status unknown) follows the style of ONLINE_FULL
void test_operational_follows_online_full_style(void) {
    LedSettings cfg = ledDefaults();
    cfg.styles[ONLINE_FULL] = ledStyle(10, 20, 30, LedPattern::SOLID);
    led.setStyles(cfg.styles);
    led.setState(OPERATIONAL);
    led.update();
    TEST_ASSERT_EQUAL(C(10, 20, 30), led.getCurrentColor());
}

// 10. setStyles() changes the colour of a state; a null pointer changes nothing
void test_setStyles_changes_state_colour(void) {
    LedSettings cfg = ledDefaults();
    cfg.styles[ERROR] = ledStyle(1, 2, 3, LedPattern::SOLID);
    led.setStyles(cfg.styles);
    led.setState(ERROR);
    led.update();
    TEST_ASSERT_EQUAL(C(1, 2, 3), led.getCurrentColor());

    led.setStyles(nullptr);
    led.update();
    TEST_ASSERT_EQUAL(C(1, 2, 3), led.getCurrentColor());
}

// 11. The access point animation is fixed: its style cannot be changed
void test_ap_mode_is_not_customizable(void) {
    LedSettings cfg = ledDefaults();
    cfg.styles[AP_MODE] = ledStyle(9, 9, 9, LedPattern::SOLID);
    led.setStyles(cfg.styles);
    led.setState(AP_MODE);
    led.update();
    TEST_ASSERT_EQUAL(TEST_COLOR_AP_MODE_BLUE, led.getCurrentColor());
}

// 12. A pattern that is OFF keeps the LED dark
void test_pattern_off_is_dark(void) {
    LedSettings cfg = ledDefaults();
    cfg.styles[ONLINE_CHARGING] = ledStyle(0, 255, 0, LedPattern::OFF);
    led.setStyles(cfg.styles);
    led.setState(ONLINE_CHARGING);
    delay(700);
    led.update();
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, led.getCurrentColor());
}

// 13. Preview: shows another state for a while, never changes the real one, then goes back
void test_preview_then_back_to_real_state(void) {
    led.setState(CONNECTING);
    led.setPreview(UPS_ALARM, 1000);
    delay(70);
    led.update();
    TEST_ASSERT_EQUAL(C(160, 0, 255), led.getCurrentColor());
    TEST_ASSERT_EQUAL(CONNECTING, led.getState());  // the preview is never the state

    delay(1000);  // the preview is over: CONNECTING again (slow blink, dark in the first half)
    led.update();
    TEST_ASSERT_EQUAL(CONNECTING, led.getState());
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, led.getCurrentColor());
}

// 14. Preview with the style being edited (not saved yet)
void test_preview_with_explicit_style(void) {
    led.setState(CONNECTING);
    const LedStyle edited = ledStyle(5, 6, 7, LedPattern::SOLID);
    led.setPreview(ERROR, 5000, &edited);
    led.update();
    TEST_ASSERT_EQUAL(C(5, 6, 7), led.getCurrentColor());
}

// 15. clearPreview() goes back to the real state at once
void test_clearPreview_returns_at_once(void) {
    led.setState(CONNECTING);
    const LedStyle edited = ledStyle(5, 6, 7, LedPattern::SOLID);
    led.setPreview(ERROR, 60000, &edited);
    led.update();
    TEST_ASSERT_EQUAL(C(5, 6, 7), led.getCurrentColor());
    led.clearPreview();
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, led.getCurrentColor());
    led.update();
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, led.getCurrentColor());  // CONNECTING starts dark
}

// 16. Night mode: reported while active, the pattern keeps running underneath
void test_night_mode_keeps_pattern_running(void) {
    LedSettings cfg = ledDefaults();
    cfg.styles[ERROR] = ledStyle(1, 2, 3, LedPattern::SOLID);
    led.setStyles(cfg.styles);
    led.setState(ERROR);
    TEST_ASSERT_FALSE(led.isNightActive());
    led.setNight(true, 0);   // 0 = dark
    TEST_ASSERT_TRUE(led.isNightActive());
    led.update();
    TEST_ASSERT_EQUAL(C(1, 2, 3), led.getCurrentColor());
    led.setNight(true, 1);   // dimmer instead of dark
    TEST_ASSERT_TRUE(led.isNightActive());
    led.setNight(false, 0);
    TEST_ASSERT_FALSE(led.isNightActive());
    led.update();
    TEST_ASSERT_EQUAL(C(1, 2, 3), led.getCurrentColor());
}

// 17. LED turned off by the user: the state and the pattern keep following the system
void test_user_off_keeps_following_state(void) {
    led.setUserEnabled(false);
    led.setState(UPS_ALARM);
    TEST_ASSERT_EQUAL(UPS_ALARM, led.getState());
    delay(70);
    led.update();
    TEST_ASSERT_EQUAL(C(160, 0, 255), led.getCurrentColor());
}

// 18. Colour test at start: red, green, blue for 0.25 s each, then dark
void test_bootTest_runs_three_colours_then_dark(void) {
    const unsigned long t0 = millis();
    led.bootTest();
    const unsigned long took = millis() - t0;
    TEST_ASSERT_TRUE(took >= 700 && took <= 900);
    TEST_ASSERT_EQUAL(TEST_COLOR_OFF, led.getCurrentColor());
}

// 19. Colour test does nothing while the LED is off by the user
void test_bootTest_skipped_when_user_off(void) {
    led.setUserEnabled(false);
    const unsigned long t0 = millis();
    led.bootTest();
    TEST_ASSERT_TRUE(millis() - t0 < 50);
}

// 20. Board without a status LED (Arduino Nano ESP32 profile: pin -1): nothing blocks, nothing is drawn
void test_board_without_led_is_inert(void) {
    DiagnosticLED none;
    none.begin(-1, -1);
    const unsigned long t0 = millis();
    none.bootTest();
    none.setPreview(UPS_ALARM, 1000);
    none.setNight(true, 0);
    none.setState(ON_BATTERY);
    none.update();
    TEST_ASSERT_TRUE(millis() - t0 < 50);
    TEST_ASSERT_EQUAL(ON_BATTERY, none.getState());
}
#undef C

void setup() {
    delay(2000);  // Stabilizzazione porta seriale

    UNITY_BEGIN();
    RUN_TEST(test_initial_state_is_connecting);
    RUN_TEST(test_setState_changes_state);
    RUN_TEST(test_operational_blink_asymmetric);
    RUN_TEST(test_ap_mode_animation);
    RUN_TEST(test_connecting_blink_slow);
    RUN_TEST(test_error_blink_fast);
    RUN_TEST(test_setState_same_state_is_noop);
    RUN_TEST(test_transition_from_operational_resets_led);
    RUN_TEST(test_ups_states_default_styles);
    RUN_TEST(test_operational_follows_online_full_style);
    RUN_TEST(test_setStyles_changes_state_colour);
    RUN_TEST(test_ap_mode_is_not_customizable);
    RUN_TEST(test_pattern_off_is_dark);
    RUN_TEST(test_preview_then_back_to_real_state);
    RUN_TEST(test_preview_with_explicit_style);
    RUN_TEST(test_clearPreview_returns_at_once);
    RUN_TEST(test_night_mode_keeps_pattern_running);
    RUN_TEST(test_user_off_keeps_following_state);
    RUN_TEST(test_bootTest_runs_three_colours_then_dark);
    RUN_TEST(test_bootTest_skipped_when_user_off);
    RUN_TEST(test_board_without_led_is_inert);
    UNITY_END();
}

void loop() {
    // Loop vuoto — i test vengono eseguiti una sola volta in setup()
}

