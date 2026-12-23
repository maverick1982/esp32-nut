/**
 * DiagnosticLED.cpp
 *
 * Draws the status LED with non-blocking patterns based on millis(), using
 * Adafruit_NeoPixel. Which state to show is decided in LedPolicy.h (main.cpp feeds it).
 */

#include "DiagnosticLED.h"

DiagnosticLED::DiagnosticLED()
    : _pin(-1),
      _powerPin(-1),
      _enabled(false),
      _userOn(true),
      _state(CONNECTING),
      _stateStart(0),
      _currentColor(0),
      _baseBrightness(10),
      _nightActive(false),
      _nightBrightness(0),
      _hbOn(false),
      _hbToggle(0),
      _previewActive(false),
      _preview(CONNECTING),
      _previewHasStyle(false),
      _previewStyle(ledStyle(0, 0, 0, LedPattern::OFF)),
      _previewStart(0),
      _previewMs(0),
      _pixels(1, -1, NEO_GRB + NEO_KHZ800) {
    const LedSettings defaults = ledDefaults();
    memcpy(_styles, defaults.styles, sizeof(_styles));
}

// HEARTBEAT keeps the behaviour it always had: dark for 5 s, then a flash of 100 ms, each time counted from
// the moment update() last changed it (so a late update() delays the flash instead of cutting it short)
void DiagnosticLED::resetHeartbeat(unsigned long now) {
    _hbOn = false;
    _hbToggle = now;
}

bool DiagnosticLED::heartbeatOn(unsigned long now) {
    if (_hbOn) {
        if (now - _hbToggle >= 100) {
            _hbOn = false;
            _hbToggle = now;
        }
    } else if (now - _hbToggle >= 5000) {
        _hbOn = true;
        _hbToggle = now;
    }
    return _hbOn;
}

bool DiagnosticLED::visible() const {
    return _userOn && !(_nightActive && _nightBrightness == 0);
}

uint8_t DiagnosticLED::effectiveBrightness() const {
    return (_nightActive && _nightBrightness > 0) ? _nightBrightness : _baseBrightness;
}

// Brightness, on/off and night mode all end here: rescales and shows the stored colour
void DiagnosticLED::applyOutput() {
    if (!_enabled) return;
    _pixels.setBrightness(effectiveBrightness());
    // setBrightness() rescales the stored colour: set it again from the original one
    _pixels.setPixelColor(0, visible() ? _currentColor : 0);
    _pixels.show();
}

void DiagnosticLED::setPixelColorAndShow(uint32_t color) {
    _currentColor = color;
    if (!_enabled || !visible()) return;
    _pixels.setPixelColor(0, color);
    _pixels.show();
}

// Powers the LED and gives its data pin to the NeoPixel driver
void DiagnosticLED::startPixels(int8_t pin, int8_t power_pin) {
    _pin = pin;
    _powerPin = power_pin;
    _enabled = pin >= 0;
    if (!_enabled) return;

    // Make sure the NeoPixel is powered
    if (power_pin >= 0) {
        pinMode(power_pin, OUTPUT);
        digitalWrite(power_pin, HIGH);
    }

    _pixels.setPin(pin);
    _pixels.begin();
}

void DiagnosticLED::setPins(int8_t pin, int8_t power_pin) {
    if (pin == _pin && power_pin == _powerPin) return;
    if (_enabled) {
        // Dark first: a LED without a signal keeps its last colour
        _pixels.setPixelColor(0, 0);
        _pixels.show();
        // show() returns with the data sent; the LED takes it after 300 us of silence
        delay(1);
        pinMode(_pin, INPUT);
        if (_powerPin >= 0) pinMode(_powerPin, INPUT);
    }
    startPixels(pin, power_pin);
    applyOutput();
}

void DiagnosticLED::begin(int8_t pin, int8_t power_pin) {
    _state = CONNECTING;
    _stateStart = millis();
    resetHeartbeat(_stateStart);
    _previewActive = false;
    _currentColor = 0;
    _baseBrightness = 10;
    _nightActive = false;
    startPixels(pin, power_pin);
    if (!_enabled) return;

    _pixels.setBrightness(_baseBrightness);
    _pixels.setPixelColor(0, 0, 0, 0);  // dark at the start
    _pixels.show();
}

void DiagnosticLED::setUserEnabled(bool on) {
    if (on == _userOn) return;
    _userOn = on;
    // Off: dark now; on: show the current colour of the pattern again
    applyOutput();
}

void DiagnosticLED::setBrightness(uint8_t value) {
    _baseBrightness = value;
    applyOutput();
}

void DiagnosticLED::setNight(bool active, uint8_t brightness) {
    if (active == _nightActive && brightness == _nightBrightness) return;
    _nightActive = active;
    _nightBrightness = brightness;
    applyOutput();
}

void DiagnosticLED::setStyles(const LedStyle* styles) {
    if (!styles) return;
    memcpy(_styles, styles, sizeof(_styles));
    // The next update() draws the new colour; nothing else to do here
}

void DiagnosticLED::setPreview(LedState state, uint32_t duration_ms, const LedStyle* style) {
    _preview = state;
    _previewHasStyle = style != nullptr;
    if (style) _previewStyle = *style;
    _previewStart = millis();
    _previewMs = duration_ms;
    _previewActive = true;
    resetHeartbeat(_previewStart);
    setPixelColorAndShow(COLOR_OFF);  // the pattern starts from its beginning
}

void DiagnosticLED::clearPreview() {
    if (!_previewActive) return;
    _previewActive = false;
    resetHeartbeat(millis());
    setPixelColorAndShow(COLOR_OFF);
}

// Changes the current state and restarts the pattern timer
void DiagnosticLED::setState(LedState state) {
    if (_state == state) return;  // nothing to change

    _state = state;
    _stateStart = millis();
    resetHeartbeat(_stateStart);
    setPixelColorAndShow(COLOR_OFF);
}

void DiagnosticLED::bootTest() {
    if (!_enabled || !visible()) return;
    const uint32_t colors[3] = { COLOR_ERROR, COLOR_OPERATIONAL, COLOR_AP_MODE_BLUE };
    for (uint8_t i = 0; i < 3; i++) {
        setPixelColorAndShow(colors[i]);
        delay(250);
    }
    setPixelColorAndShow(COLOR_OFF);
}

void DiagnosticLED::update() {
    const unsigned long now = millis();
    if (_previewActive && (now - _previewStart) >= _previewMs) {
        _previewActive = false;
        resetHeartbeat(now);
        setPixelColorAndShow(COLOR_OFF);
    }

    const LedState shown = _previewActive ? _preview : _state;
    const unsigned long t = now - (_previewActive ? _previewStart : _stateStart);

    uint32_t color;
    if (shown == AP_MODE) {
        // Fixed 8 s animation: 4 s of fast blue/red, 4 s dark
        const unsigned long phase = t % 8000;
        if (phase < 4000) {
            color = ((phase / 125) % 2 == 0) ? COLOR_AP_MODE_BLUE : COLOR_AP_MODE_RED;
        } else {
            color = COLOR_OFF;
        }
    } else {
        // OPERATIONAL (UPS status unknown) follows ONLINE_FULL, as in ledStyleFor()
        const LedStyle& style = (_previewActive && _previewHasStyle) ? _previewStyle
                                : (shown == OPERATIONAL)            ? _styles[ONLINE_FULL]
                                                                    : _styles[shown < LED_STATE_COUNT ? shown : CONNECTING];
        const uint16_t level = style.pattern == LedPattern::HEARTBEAT ? (heartbeatOn(now) ? 255 : 0)
                                                                      : ledPatternLevel(style.pattern, (uint32_t)t);
        // The alternating patterns switch between two colours; the others only use the first
        const bool second = ledPatternSecondColor(style.pattern, (uint32_t)t);
        const uint8_t r = second ? style.r2 : style.r;
        const uint8_t g = second ? style.g2 : style.g;
        const uint8_t b = second ? style.b2 : style.b;
        color = Adafruit_NeoPixel::Color((uint8_t)(r * level / 255),
                                         (uint8_t)(g * level / 255),
                                         (uint8_t)(b * level / 255));
    }

    if (color != _currentColor) setPixelColorAndShow(color);
}

// Current state of the LED
LedState DiagnosticLED::getState() const {
    return _state;
}

// Last colour set
uint32_t DiagnosticLED::getCurrentColor() const {
    return _currentColor;
}
