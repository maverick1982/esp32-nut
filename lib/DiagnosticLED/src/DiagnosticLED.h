#ifndef DIAGNOSTIC_LED_H
#define DIAGNOSTIC_LED_H

#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include "LedPolicy.h"

// Blink periods of the historical patterns (milliseconds), now in LedPolicy.h
static const unsigned long LED_BLINK_SLOW_MS = 1000;  // slow blink (CONNECTING)
static const unsigned long LED_BLINK_FAST_MS = 125;   // fast blink (ERROR)

#define COLOR_CONNECTING Adafruit_NeoPixel::Color(255, 255, 0)
#define COLOR_OPERATIONAL Adafruit_NeoPixel::Color(0, 255, 0)
#define COLOR_ERROR Adafruit_NeoPixel::Color(255, 0, 0)
#define COLOR_AP_MODE_BLUE Adafruit_NeoPixel::Color(0, 0, 255)
#define COLOR_AP_MODE_RED Adafruit_NeoPixel::Color(255, 0, 0)
#define COLOR_OFF 0

// The states (LedState) and the pattern engine (LedPattern, LedStyle) are in LedPolicy.h:
// pure logic shared with the native tests. This class only draws them on the NeoPixel.
//
// Every state except AP_MODE has a style (colour + pattern) that the user can change on the
// Board page; the defaults reproduce the historical look of the four original states.

class DiagnosticLED {
public:
    DiagnosticLED();

    // Pins from the board profile (US-090); a pin of -1 means no LED: every call is a no-op
    void begin(int8_t pin, int8_t power_pin);

    // Moves the LED to other pins while the board runs (US-180): the old pins are released
    // and the LED goes on from the new one, with the same state, colours and brightness.
    // The caller checks the pin first: after a pin the chip refuses, Adafruit_NeoPixel 1.15.5
    // does not draw any more until a restart
    void setPins(int8_t pin, int8_t power_pin);

    // Sets the current state of the LED
    void setState(LedState state);

    // User settings of the Board page (US-094): off keeps following the state but
    // shows nothing; brightness is the NeoPixel value (0-255)
    void setUserEnabled(bool on);
    void setBrightness(uint8_t value);

    // Night mode: while active the LED uses its own brightness (0 = dark). The normal
    // brightness comes back when it ends
    void setNight(bool active, uint8_t brightness);

    // Colour and pattern of each state: LED_STATE_COUNT entries indexed by LedState
    void setStyles(const LedStyle* styles);

    // Shows a state for duration_ms whatever the real one is (the preview button of the
    // Board page), then goes back to the real state. style: what to draw (the colour and
    // pattern being edited); null = the style of the state
    void setPreview(LedState state, uint32_t duration_ms, const LedStyle* style = nullptr);
    void clearPreview();

    // Red, green and blue for a quarter of a second each, to check the LED and its colour
    // order at power on. Blocks for about 0.75 s; does nothing when the LED is off
    void bootTest();

    // Updates the pattern; call it in the main loop
    void update();

    // Current state (never the preview)
    LedState getState() const;

    // The LED is in night mode right now (the page shows it)
    bool isNightActive() const { return _nightActive; }

    // Last colour set
    uint32_t getCurrentColor() const;

private:
    int8_t _pin;
    int8_t _powerPin;
    bool _enabled;      // the board has a LED and begin() ran
    bool _userOn;       // the user did not turn it off
    LedState _state;
    unsigned long _stateStart;
    uint32_t _currentColor;
    uint8_t _baseBrightness;
    bool _nightActive;
    uint8_t _nightBrightness;
    LedStyle _styles[LED_STATE_COUNT];
    bool _hbOn;                  // HEARTBEAT: the flash is on now
    unsigned long _hbToggle;     // HEARTBEAT: when it last changed
    bool _previewActive;
    LedState _preview;
    bool _previewHasStyle;
    LedStyle _previewStyle;
    unsigned long _previewStart;
    unsigned long _previewMs;
    Adafruit_NeoPixel _pixels;

    bool heartbeatOn(unsigned long now);
    void resetHeartbeat(unsigned long now);
    bool visible() const;
    uint8_t effectiveBrightness() const;
    void applyOutput();
    void startPixels(int8_t pin, int8_t power_pin);
    void setPixelColorAndShow(uint32_t color);
};

#endif // DIAGNOSTIC_LED_H
