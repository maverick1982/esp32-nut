/*
 * esp32-nut
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Contains code and data derived from Network UPS Tools (https://networkupstools.org/),
 * GPL-2.0-or-later, modified for esp32-nut in 2026.
 *
 * server/netset.c (checks of a SET VAR):
 *   Copyright (C) 2003 Russell Kroll <rkroll@exploits.org>
 *
 * server/desc.c (lookup of the variable descriptions):
 *   Copyright (C) 2003 Russell Kroll <rkroll@exploits.org>
 *
 * data/cmdvartab (variable descriptions): Network UPS Tools project.
 */

#ifndef UPS_VARIABLES_H
#define UPS_VARIABLES_H

// Writable variables and variable descriptions as the NUT server and the web API see
// them, without HID (US-103). The HID -> NUT tables stay in NutTable.h.

#include <stdint.h>
#include <string.h>
#include <vector>

namespace NutTable {

// Case-insensitive equality, as strcasecmp() in upstream lookups
inline bool equalsIgnoreCase(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a + 32) : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b + 32) : *b;
        if (ca != cb) return false;
        a++;
        b++;
    }
    return *a == *b;
}

// The first n characters of a and b equal ignoring case, as strncasecmp() == 0 (US-106)
inline bool equalsIgnoreCaseN(const char* a, const char* b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        char ca = (a[i] >= 'A' && a[i] <= 'Z') ? (char)(a[i] + 32) : a[i];
        char cb = (b[i] >= 'A' && b[i] <= 'Z') ? (char)(b[i] + 32) : b[i];
        if (ca != cb) return false;
        if (!ca) return true;
    }
    return true;
}

inline int compareIgnoreCase(const char* a, const char* b) {
    while (*a && *b) {
        int ca = (*a >= 'A' && *a <= 'Z') ? *a + 32 : *a;
        int cb = (*b >= 'A' && *b <= 'Z') ? *b + 32 : *b;
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

// A writable variable as the NUT server reports it
struct RWVariable {
    const char* name;
    uint8_t aux;
    std::vector<const char*> enums;
    bool driver_side; // value kept by the firmware (HU_FLAG_ABSENT rows, ups.delay.*), US-068
};

// Outcome of a SET VAR (US-067): the STAT_SET_* results of upstream's setvar(), plus the
// host without a device. HANDLED is OK.
enum class SetStatus { OK, UNKNOWN, CONVERSION_FAILED, FAILED, NOT_CONNECTED };

// Outcome of the value checks of a SET VAR, before anything reaches the UPS (US-068)
enum class SetCheck { OK, NOT_WRITABLE, INVALID_AUX, TOO_LONG, INVALID_VALUE };

// Steps 5-8 of set_var() in upstream's server/netset.c, shared by the NUT server and the
// Web UI: the variable must be in the LIST RW catalog (strcasecmp, else READONLY), aux < 1
// is the "insanity from the driver" (SET-FAILED), then the length (TOO-LONG) and the ENUM
// values compared with strcmp (INVALID-VALUE). Every writable variable is ST_FLAG_STRING
// (US-066) and usbhid-ups declares no ranges. var points to the matching entry whenever
// the lookup succeeds, also when a later check fails; nullptr for NOT_WRITABLE.
inline SetCheck checkSetValue(const std::vector<RWVariable>& rw, const char* name, const char* value,
                              const RWVariable*& var) {
    var = nullptr;
    for (const auto& v : rw) {
        if (equalsIgnoreCase(v.name, name)) {
            var = &v;
            break;
        }
    }
    if (!var) return SetCheck::NOT_WRITABLE;
    if (var->aux < 1) return SetCheck::INVALID_AUX;
    if (!value) value = "";
    if (strlen(value) > var->aux) return SetCheck::TOO_LONG;
    if (!var->enums.empty()) {
        for (const char* e : var->enums) {
            if (strcmp(e, value) == 0) return SetCheck::OK;
        }
        return SetCheck::INVALID_VALUE;
    }
    return SetCheck::OK;
}

// Every VARDESC line of nut_repo/data/cmdvartab, in the order of the file (US-071), matched
// case-insensitively as desc.c:list_get(). nullptr when cmdvartab has none. The rows come
// from scripts/cmdvartab_descs.py; test_rw_catalog checks them against cmdvartab.
inline const char* describe(const char* name) {
    struct Desc { const char* name; const char* desc; };
    static const Desc descs[] = {
        { "ups.alarm", "UPS alarms" },
        { "ups.status", "UPS status" },
        { "ups.time", "Internal UPS clock time" },
        { "ups.date", "Internal UPS clock date" },
        { "ups.efficiency", "Efficiency of the UPS" },
        { "ups.model", "UPS model" },
        { "ups.mfr", "UPS manufacturer" },
        { "ups.mfr.date", "UPS manufacturing date" },
        { "ups.serial", "UPS serial number" },
        { "ups.vendorid", "Vendor ID for USB devices" },
        { "ups.productid", "Product ID for USB devices" },
        { "ups.firmware", "UPS firmware" },
        { "ups.firmware.aux", "Auxiliary device firmware" },
        { "ups.temperature", "UPS temperature (degrees C)" },
        { "ups.load", "Load on UPS (percent of full)" },
        { "ups.load.energysave", "Load on UPS that triggers energysave (percent)" },
        { "ups.load.high", "Load when UPS switches to overload condition (percent)" },
        { "ups.id", "UPS system identifier" },
        { "ups.delay.start", "Interval to wait before (re)starting the load (seconds)" },
        { "ups.delay.reboot", "Interval to wait before rebooting the UPS (seconds)" },
        { "ups.delay.shutdown", "Interval to wait after shutdown with delay command (seconds)" },
        { "ups.timer.start", "Time before the load will be started (seconds)" },
        { "ups.timer.reboot", "Time before the load will be rebooted (seconds)" },
        { "ups.timer.shutdown", "Time before the load will be shutdown (seconds)" },
        { "ups.test.interval", "Interval between self tests (seconds)" },
        { "ups.test.result", "Results of last self test" },
        { "ups.display.language", "Language to use on front panel" },
        { "ups.contacts", "UPS external contact sensors" },
        { "ups.power", "Current value of apparent power (VA)" },
        { "ups.power.nominal", "UPS power rating (VA)" },
        { "ups.realpower", "Current value of real power (W)" },
        { "ups.realpower.nominal", "UPS real power rating (W)" },
        { "ups.beeper.status", "UPS beeper status" },
        { "ups.type", "UPS type" },
        { "ups.start.auto", "UPS starts when mains is (re)applied" },
        { "ups.start.battery", "Allow to start UPS from battery" },
        { "ups.start.reboot", "UPS reboots when power returns during shutdown delay" },
        { "ups.shutdown", "Enable or disable UPS shutdown ability (poweroff)" },
        { "input.voltage", "Input voltage (V)" },
        { "input.voltage.extended", "Extended input voltage range" },
        { "input.voltage.maximum", "Maximum incoming voltage seen (V)" },
        { "input.voltage.minimum", "Minimum incoming voltage seen (V)" },
        { "input.voltage.status", "Voltage status relative to the thresholds" },
        { "input.voltage.low.warning", "Input voltage low warning threshold (V)" },
        { "input.voltage.low.critical", "Input voltage low critical threshold (V)" },
        { "input.voltage.high.warning", "Input voltage high warning threshold (V)" },
        { "input.voltage.high.critical", "Input voltage high critical threshold (V)" },
        { "input.voltage.nominal", "Nominal input voltage (V)" },
        { "input.transfer.reason", "Reason for last transfer to battery" },
        { "input.transfer.low", "Low voltage transfer point (V)" },
        { "input.transfer.high", "High voltage transfer point (V)" },
        { "input.transfer.eco.low", "Low voltage ECO transfer point (V)" },
        { "input.transfer.bypass.low", "Low voltage Bypass transfer point (V)" },
        { "input.transfer.eco.high", "High voltage ECO transfer point (V)" },
        { "input.transfer.bypass.high", "High voltage Bypass transfer point (V)" },
        { "input.transfer.frequency.bypass.range", "Frequency range Bypass transfer point (percent of nominal Hz)" },
        { "input.transfer.frequency.eco.range", "Frequency range ECO transfer point (percent of nominal Hz)" },
        { "input.transfer.hysteresis", "Threshold of switching protection modes, voltage transfer point (V)" },
        { "input.transfer.low.min", "smallest settable low voltage transfer point (V)" },
        { "input.transfer.low.max", "greatest settable low voltage transfer point (V)" },
        { "input.transfer.high.min", "smallest settable high voltage transfer point (V)" },
        { "input.transfer.high.max", "greatest settable high voltage transfer point (V)" },
        { "input.eco.switchable", "Input High Efficiency (aka ECO) mode switch" },
        { "input.transfer.bypass.forced", "Rule for allow auto Bypass switch (on/off) transfer modes (enabled or disabled)" },
        { "input.transfer.bypass.overload", "Rule for auto transfer on Bypass when overload (enabled or disabled)" },
        { "input.transfer.bypass.outlimits", "Rule for auto transfer on Bypass when out of tolerance (enabled or disabled)" },
        { "input.bypass.switchable", "Input auto transfer on Bypass when overload or out of tolerance (enabled or disabled)" },
        { "input.bypass.switch.on", "Put the UPS in Bypass mode" },
        { "input.bypass.switch.off", "Take the UPS out of Bypass mode" },
        { "input.bypass.voltage", "Input bypass voltage (V)" },
        { "input.bypass.frequency", "Input bypass frequency (Hz)" },
        { "input.sensitivity", "Input power sensitivity" },
        { "input.quality", "Input power quality" },
        { "input.current", "Input current (A)" },
        { "input.current.nominal", "Nominal input current (A)" },
        { "input.current.status", "Current status relative to the thresholds" },
        { "input.current.low.warning", "Input current low warning threshold (A)" },
        { "input.current.low.critical", "Input current low critical threshold (A)" },
        { "input.current.high.warning", "Input current high warning threshold (A)" },
        { "input.current.high.critical", "Input current high critical threshold (A)" },
        { "input.frequency", "Input line frequency (Hz)" },
        { "input.frequency.extended", "Extended input frequency range" },
        { "input.frequency.status", "Frequency status" },
        { "input.frequency.nominal", "Nominal input line frequency (Hz)" },
        { "input.frequency.low", "Minimum input line frequency (Hz)" },
        { "input.frequency.high", "Maximum input line frequency (Hz)" },
        { "input.transfer.boost.low", "Low voltage boosting transfer point (V)" },
        { "input.transfer.boost.high", "High voltage boosting transfer point (V)" },
        { "input.transfer.trim.low", "Low voltage trimming transfer point (V)" },
        { "input.transfer.trim.high", "High voltage trimming transfer point (V)" },
        { "input.transfer.delay", "Delay before transfer to mains" },
        { "input.load", "Load on (ePDU) input (percent of full)" },
        { "input.realpower", "Current sum value of all (ePDU) phases real power (W)" },
        { "input.power", "Current sum value of all (ePDU) phases apparent power (VA)" },
        { "input.source", "The current input power source" },
        { "input.source.preferred", "The preferred input power source" },
        { "output.voltage", "Output voltage (V)" },
        { "output.voltage.nominal", "Nominal output voltage (V)" },
        { "output.frequency", "Output frequency (Hz)" },
        { "output.frequency.nominal", "Nominal output frequency (Hz)" },
        { "output.current", "Output current (A)" },
        { "output.current.nominal", "Nominal output current (A)" },
        { "battery.charge", "Battery charge (percent of full)" },
        { "battery.charge.approx", "Rough approximation of battery charge" },
        { "battery.charge.low", "Remaining battery level when UPS switches to LB (percent)" },
        { "battery.charge.restart", "Minimum battery level for restart after power off (percent)" },
        { "battery.charge.warning", "Battery level when UPS switches to Warning state (percent)" },
        { "battery.voltage", "Battery voltage (V)" },
        { "battery.current", "Battery current (A)" },
        { "battery.capacity", "Battery capacity (Ah)" },
        { "battery.temperature", "Battery temperature (degrees C)" },
        { "battery.voltage.nominal", "Nominal battery voltage (V)" },
        { "battery.runtime", "Battery runtime (seconds)" },
        { "battery.runtime.low", "Remaining battery runtime when UPS switches to LB (seconds)" },
        { "battery.alarm.threshold", "Battery alarm threshold" },
        { "battery.date", "Battery change date" },
        { "battery.mfr.date", "Battery manufacturing date" },
        { "battery.packs", "Number of battery packs" },
        { "battery.packs.bad", "Number of bad battery packs" },
        { "battery.type", "Battery chemistry" },
        { "battery.protection", "Prevent deep discharge of battery" },
        { "battery.energysave", "Switch off when running on battery and no/low load" },
        { "battery.energysave.load", "Switch off UPS if on battery and load level lower (percent)" },
        { "battery.energysave.delay", "Delay before switch off UPS if on battery and load level low (min)" },
        { "battery.energysave.realpower", "Switch off UPS if on battery and load level lower (Watts)" },
        { "battery.charger.status", "Battery charger status" },
        { "battery.charger.type", "Type of battery charger" },
        { "ambient.temperature", "Ambient temperature (degrees C)" },
        { "ambient.temperature.alarm", "Ambient temperature alarm is active" },
        { "ambient.temperature.status", "Ambient temperature status relative to the configured thresholds" },
        { "ambient.temperature.alarm.maximum", "Maximum allowed ambient temperature (degrees C)" },
        { "ambient.temperature.alarm.minimum", "Minimum allowed ambient temperature (degrees C)" },
        { "ambient.temperature.alarm.enable", "Enable ambient temperature alarm" },
        { "ambient.temperature.low", "Temperature threshold low (degrees C)" },
        { "ambient.temperature.low.warning", "Temperature threshold low warning (degrees C)" },
        { "ambient.temperature.low.critical", "Temperature threshold low critical (degrees C)" },
        { "ambient.temperature.high", "Temperature threshold high (degrees C)" },
        { "ambient.temperature.high.warning", "Temperature threshold high warning (degrees C)" },
        { "ambient.temperature.high.critical", "Temperature threshold high critical (degrees C)" },
        { "ambient.humidity", "Ambient humidity (percent)" },
        { "ambient.humidity.alarm", "Ambient humidity alarm is active" },
        { "ambient.humidity.status", "Ambient humidity status relative to the configured thresholds" },
        { "ambient.humidity.alarm.maximum", "Maximum allowed ambient humidity (percent)" },
        { "ambient.humidity.alarm.minimum", "Minimum allowed ambient humidity (percent)" },
        { "ambient.humidity.alarm.enable", "Enable ambient humidity alarm" },
        { "ambient.humidity.low", "Ambient humidity threshold low (percent)" },
        { "ambient.humidity.low.warning", "Ambient humidity threshold low warning (percent)" },
        { "ambient.humidity.low.critical", "Ambient humidity threshold low critical (percent)" },
        { "ambient.humidity.high", "Ambient humidity threshold high (percent)" },
        { "ambient.humidity.high.warning", "Ambient humidity threshold high warning (percent)" },
        { "ambient.humidity.high.critical", "Ambient humidity threshold high critical (percent)" },
        { "ambient.present", "Ambient sensor presence" },
        { "ambient.contacts.1.status", "State of the dry contact sensor 1" },
        { "ambient.contacts.2.status", "State of the dry contact sensor 2" },
        { "outlet.id", "Outlet system identifier" },
        { "outlet.desc", "Outlet description" },
        { "outlet.switch", "Outlet switch control" },
        { "outlet.status", "Outlet switch status" },
        { "outlet.protect.status", "Outlet protection status" },
        { "outlet.switchable", "Outlet switch ability" },
        { "outlet.autoswitch.charge.low", "Remaining battery level to power off this outlet (percent)" },
        { "outlet.delay.shutdown", "Interval to wait before shutting down this outlet (seconds)" },
        { "outlet.delay.start", "Interval to wait before restarting this outlet (seconds)" },
        { "outlet.1.id", "Outlet system identifier" },
        { "outlet.1.desc", "Outlet description" },
        { "outlet.1.switch", "Outlet switch control" },
        { "outlet.1.status", "Outlet switch status" },
        { "outlet.1.protect.status", "Outlet protection status" },
        { "outlet.1.switchable", "Outlet switch ability" },
        { "outlet.1.ecocontrol", "Master Outlet used to automatically power off the slave outlets" },
        { "outlet.1.autoswitch.charge.low", "Remaining battery level to power off this outlet (percent)" },
        { "outlet.1.delay.shutdown", "Interval to wait before shutting down this outlet (seconds)" },
        { "outlet.1.delay.start", "Interval to wait before restarting this outlet (seconds)" },
        { "outlet.1.designator", "Outlet designator" },
        { "outlet.2.id", "Outlet system identifier" },
        { "outlet.2.desc", "Outlet description" },
        { "outlet.2.switch", "Outlet switch control" },
        { "outlet.2.status", "Outlet switch status" },
        { "outlet.2.protect.status", "Outlet protection status" },
        { "outlet.2.switchable", "Outlet switch ability" },
        { "outlet.2.ecocontrol", "Master Outlet used to automatically power off the slave outlets" },
        { "outlet.2.autoswitch.charge.low", "Remaining battery level to power off this outlet (percent)" },
        { "outlet.2.delay.shutdown", "Interval to wait before shutting down this outlet (seconds)" },
        { "outlet.2.delay.start", "Interval to wait before restarting this outlet (seconds)" },
        { "device.part", "Device part number" },
        { "device.mfr", "Device manufacturer" },
        { "device.model", "Device model" },
        { "device.serial", "Device serial number" },
        { "device.type", "Device type" },
        { "device.description", "Device description" },
        { "device.contact", "Device administrator name" },
        { "device.location", "Device physical location" },
        { "device.macaddr", "Physical network address of the device" },
        { "device.uptime", "Device uptime in seconds" },
        { "device.count", "Total number of daisychained devices" },
        { "device.usb.version", "Device USB version" },
        { "server.info", "Server information" },
        { "server.version", "Server version" },
        { "driver.name", "Driver name" },
        { "driver.debug", "Current debug verbosity level of the driver program" },
        { "driver.flag.allow_killpower", "Safety flip-switch to allow the driver daemon to send UPS shutdown command (accessible via driver.killpower)" },
        { "driver.version", "Driver version - NUT release" },
        { "driver.version.internal", "Internal driver version" },
        { "driver.version.usb", "USB library version" },
        { "driver.version.data", "Version of the internal data mapping, for generic drivers" },
        { "driver.state", "Current state in driver's lifecycle" },
    };
    if (!name) return nullptr;
    for (const Desc& d : descs) {
        if (equalsIgnoreCase(d.name, name)) return d.desc;
    }
    return nullptr;
}

} // namespace NutTable

#endif // UPS_VARIABLES_H
