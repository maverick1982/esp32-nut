#ifndef CORE_UPS_LED_FLAGS_H
#define CORE_UPS_LED_FLAGS_H

#include "LedPolicy.h"
#include "UPSData.h"

/**
 * The state of the UPS the status LED looks at: the tokens of UPSData::statusFlags(), the same
 * computation as the NUT status string (ignorelb included), mapped to the LED bits. No String is
 * built, so the LED can look at the UPS several times a second without touching the heap.
 */
inline uint8_t ledFlagsFromUps(const UPSData& d, int* battery_pct = nullptr) {
    if (battery_pct) {
        const String* value = d.find("battery.charge");
        const float charge = value ? value->toFloat() : -1.0f;
        *battery_pct = charge >= 0 ? (int)(charge + 0.5f) : -1;
    }
    static const struct { uint16_t token; uint8_t led; } map[] = {
        { UPSStatusFlags::OL, LED_UPS_OL },     { UPSStatusFlags::OB, LED_UPS_OB },
        { UPSStatusFlags::CHRG, LED_UPS_CHRG }, { UPSStatusFlags::LB, LED_UPS_LB },
        { UPSStatusFlags::OVER, LED_UPS_OVER }, { UPSStatusFlags::RB, LED_UPS_RB },
        { UPSStatusFlags::ALARM, LED_UPS_ALARM },
    };
    const UPSStatusFlags s = UPSData::statusFlags(d);
    uint8_t f = 0;
    for (const auto& m : map) {
        if (s.has(m.token)) f |= m.led;
    }
    return f;
}

#endif // CORE_UPS_LED_FLAGS_H
