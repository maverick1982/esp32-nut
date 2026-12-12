#ifndef CORE_UPS_LED_FLAGS_H
#define CORE_UPS_LED_FLAGS_H

#include "LedPolicy.h"
#include "UPSData.h"

/**
 * The state of the UPS the status LED looks at, taken from the flags of the UPS data.
 *
 * UPSData::computeUPSStatusString() says the same in a String; this builds none: find() and flagSet()
 * compare in place, and battery.charge is read with toFloat() on the stored value. So the LED can look at
 * the UPS several times a second without touching the heap. It follows the token logic of
 * computeUPSStatusString() (OL/OB from ACPresent, CHRG qualified by FullyCharged, LB, OVER, RB, ALARM);
 * test_led_flags checks that both agree for every combination of the flags, so a change there that
 * this one does not follow fails the test.
 */
inline uint8_t ledFlagsFromUps(const UPSData& d, int* battery_pct = nullptr) {
    const bool hasAc = d.find("ups.status.ac_present") != nullptr;
    const bool acPresent = UPSData::flagSet(d, "ups.status.ac_present");
    const bool dischrg = UPSData::flagSet(d, "ups.status.discharging");
    const bool good = UPSData::flagSet(d, "ups.status.good");
    const bool online = hasAc ? acPresent : (good && !dischrg);

    const String* chargeValue = d.find("battery.charge");
    const float charge = chargeValue ? chargeValue->toFloat() : -1.0f;
    if (battery_pct) *battery_pct = charge >= 0 ? (int)(charge + 0.5f) : -1;

    uint8_t f = 0;
    if (online) f |= LED_UPS_OL;
    if (hasAc ? !acPresent : dischrg) f |= LED_UPS_OB;

    // CHRG: the flag only qualifies an active charging state; FullyCharged hides it when present,
    // otherwise battery.charge in (0, 100) decides
    if (UPSData::flagSet(d, "ups.status.charging")) {
        if (d.find("ups.status.fully_charged")) {
            if (!UPSData::flagSet(d, "ups.status.fully_charged")) f |= LED_UPS_CHRG;
        } else if (charge > 0.0f && charge < 100.0f) {
            f |= LED_UPS_CHRG;
        }
    }

    // LB covers lowbatt, timelimitexp and shutdownimm; RB covers replacebatt and nobattery
    if (UPSData::flagSet(d, "ups.status.battery_low") || UPSData::flagSet(d, "ups.status.remaining_time_limit_expired") ||
        UPSData::flagSet(d, "ups.status.shutdown_imminent")) f |= LED_UPS_LB;
    if (UPSData::flagSet(d, "ups.status.overload")) f |= LED_UPS_OVER;
    if (UPSData::flagSet(d, "ups.status.replace_battery") || UPSData::flagSet(d, "ups.status.no_battery")) f |= LED_UPS_RB;
    // ups.alarm is published only while an alarm is active
    if (d.find("ups.alarm")) f |= LED_UPS_ALARM;
    return f;
}

#endif // CORE_UPS_LED_FLAGS_H
