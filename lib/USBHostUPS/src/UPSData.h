#ifndef UPS_DATA_H
#define UPS_DATA_H

#include <Arduino.h>
#include <cmath>
#include <stdlib.h>
#include <vector>

struct UPSParameter {
    String key;
    String value;
};

// Where the ups.realpower estimate comes from (US-146): the custom variables of the NUT
// Server tab or the nominal powers of the UPS, in W or in VA (x 0.6)
enum class RealPowerSource : uint8_t { NONE, CUSTOM_W, UPS_W, CUSTOM_VA, UPS_VA };

// ignorelb of the NUT Server tab (US-158, #159), the ignorelb flag of ups.conf: the LB of the
// UPS is dropped and LB comes from battery.charge < battery.charge.low or battery.runtime <
// battery.runtime.low (dstate.c status_set_callback() / status_commit()). The strings are
// the custom variables of these keys, empty when there is none: as override.<var>, they win
// over the UPS values.
struct LowBatteryRule {
    bool ignorelb = false;
    String charge;
    String charge_low;
    String runtime;
    String runtime_low;
};

// The pairs ignorelb can use (the check of main.c after upsdrv_updateinfo(), US-158)
enum class LowBatteryMethod : uint8_t { NONE, CHARGE, RUNTIME, CHARGE_AND_RUNTIME };

inline const char* lowBatteryMethodName(LowBatteryMethod m) {
    switch (m) {
        case LowBatteryMethod::CHARGE: return "charge";
        case LowBatteryMethod::RUNTIME: return "runtime";
        case LowBatteryMethod::CHARGE_AND_RUNTIME: return "charge+runtime";
        default: return "none";
    }
}

// The ups.status tokens of UPSData::statusFlags(), one bit each, in the order
// computeUPSStatusString() writes them. For the consumers that only test the state (the status
// LED): they get it without building the status String
struct UPSStatusFlags {
    enum Token : uint16_t {
        CAL = 1u << 0,
        OL = 1u << 1,
        OB = 1u << 2,
        DISCHRG = 1u << 3,
        CHRG = 1u << 4,
        LB = 1u << 5,
        OVER = 1u << 6,
        RB = 1u << 7,
        TRIM = 1u << 8,
        BOOST = 1u << 9,
        BYPASS = 1u << 10,
        OFF = 1u << 11,
        FSD = 1u << 12,
        ALARM = 1u << 13
    };
    uint16_t tokens = 0;
    // ignorelb decides LB (US-158): the LB of the UPS is dropped and the string writes LB after
    // the other tokens, as status_commit()
    bool lb_from_rule = false;

    bool has(uint16_t token) const { return (tokens & token) != 0; }
};

struct UPSData {
private:
    std::vector<UPSParameter> _parameters;
    bool _realPowerMeasured = false;
    bool _realPowerEstimated = false; // ups.realpower written by updateRealPower() (US-146)
    float _customRealNominal = 0.0f;     // custom ups.realpower.nominal, W (US-146)
    float _customApparentNominal = 0.0f; // custom ups.power.nominal, VA (US-146)
    RealPowerSource _realPowerSource = RealPowerSource::NONE; // of the last estimate (US-146)
    float _realPowerSourceNominal = 0.0f;
    LowBatteryRule _lbRule; // ignorelb and its custom variables (US-158)
    uint32_t _writes = 0;

    // The value ignorelb compares: the custom variable when set, else the UPS key (US-158)
    static const String* lbValue(const UPSData& d, const char* key, const String& custom) {
        return custom.length() ? &custom : d.find(key);
    }

    void setRealPowerSource(RealPowerSource source, float nominal) {
        _realPowerSource = source;
        _realPowerSourceNominal = nominal;
    }

public:
    UPSData() {
    }

    void set(const String& key, const String& value) {
        _writes++;
        for (auto& param : _parameters) {
            if (param.key == key) {
                param.value = value;
                return;
            }
        }
        _parameters.push_back({key, value});
    }

    // Writes done by set() and remove() since construction, for the tests (US-073)
    uint32_t writes() const { return _writes; }

    // The value of key without copying it, nullptr when missing (US-073)
    const String* find(const char* key) const {
        for (const auto& param : _parameters) {
            if (param.key == key) return &param.value;
        }
        return nullptr;
    }

    // True when key holds exactly value; no temporary String (US-073, ADR 0007)
    bool valueEquals(const char* key, const String& value) const {
        const String* v = find(key);
        return v && *v == value;
    }

    String get(const String& key, const String& defaultValue = "") const {
        for (const auto& param : _parameters) {
            if (param.key == key) {
                return param.value;
            }
        }
        return defaultValue;
    }

    bool hasKey(const String& key) const {
        for (const auto& param : _parameters) {
            if (param.key == key) {
                return true;
            }
        }
        return false;
    }

    void remove(const String& key) {
        for (auto it = _parameters.begin(); it != _parameters.end(); ++it) {
            if (it->key == key) {
                _parameters.erase(it);
                _writes++;
                return;
            }
        }
    }

    float getFloat(const String& key, float defaultVal = 0.0f) const {
        if (!hasKey(key)) return defaultVal;
        return get(key).toFloat();
    }

    bool getBool(const String& key, bool defaultVal = false) const {
        if (!hasKey(key)) return defaultVal;
        String val = get(key);
        return (val == "1" || val == "true" || val == "yes" || val == "enabled");
    }

    const std::vector<UPSParameter>& getAll() const {
        return _parameters;
    }



    // --- LOGIC ---
    // getBool() without the String copy: the same true values (US-107)
    static bool flagSet(const UPSData& d, const char* key) {
        const String* v = d.find(key);
        return v && (*v == "1" || *v == "true" || *v == "yes" || *v == "enabled");
    }

    // ignorelb and the custom values of the four battery keys (US-158): they stay out of the
    // keys, as the custom nominal powers, so the telemetry and the NUT clients see the
    // custom variables through the overrides only
    void setLowBatteryRule(const LowBatteryRule& rule) { _lbRule = rule; }
    const LowBatteryRule& lowBatteryRule() const { return _lbRule; }

    // Which pairs ignorelb can compare (US-158): battery.charge with battery.charge.low,
    // battery.runtime with battery.runtime.low, each value from the custom variable or the
    // UPS. Upstream checks it once after the first upsdrv_updateinfo() and exits with a fatal
    // error without a pair (main.c); here the values change while running, so it is checked
    // each time. missing gets the absent keys of the two pairs, separated by ", "
    static LowBatteryMethod lowBatteryMethod(const UPSData& d, String* missing = nullptr) {
        static const char* const keys[4] = { "battery.charge", "battery.charge.low",
                                             "battery.runtime", "battery.runtime.low" };
        const String* customs[4] = { &d._lbRule.charge, &d._lbRule.charge_low,
                                     &d._lbRule.runtime, &d._lbRule.runtime_low };
        bool present[4];
        if (missing) *missing = "";
        for (int i = 0; i < 4; i++) {
            present[i] = lbValue(d, keys[i], *customs[i]) != nullptr;
            if (!present[i] && missing) {
                if (missing->length()) *missing += ", ";
                *missing += keys[i];
            }
        }
        bool charge = present[0] && present[1];
        bool runtime = present[2] && present[3];
        if (charge && runtime) return LowBatteryMethod::CHARGE_AND_RUNTIME;
        if (charge) return LowBatteryMethod::CHARGE;
        if (runtime) return LowBatteryMethod::RUNTIME;
        return LowBatteryMethod::NONE;
    }

    // LB of ignorelb, as status_commit() (dstate.c): battery.charge below battery.charge.low,
    // else battery.runtime below battery.runtime.low, compared as strtol(.., 10) integers
    // (39.6 against 40 is LB)
    static bool lowBatteryFromRule(const UPSData& d) {
        const String* val = lbValue(d, "battery.charge", d._lbRule.charge);
        const String* low = lbValue(d, "battery.charge.low", d._lbRule.charge_low);
        if (val && low && strtol(val->c_str(), nullptr, 10) < strtol(low->c_str(), nullptr, 10)) return true;
        val = lbValue(d, "battery.runtime", d._lbRule.runtime);
        low = lbValue(d, "battery.runtime.low", d._lbRule.runtime_low);
        return val && low && strtol(val->c_str(), nullptr, 10) < strtol(low->c_str(), nullptr, 10);
    }

    // The ups.status tokens of the internal ups.status.* keys, as bits. Reads the values in
    // place (find(), flagSet()): no String is built, so it can run several times a second
    static UPSStatusFlags statusFlags(const UPSData& d) {
        UPSStatusFlags f;
        // ignorelb with a pair to compare (US-158): the LB of the UPS is dropped, as
        // status_set_callback() (dstate.c), and LB is appended after the other tokens, as
        // status_commit(). Without a pair the LB of the UPS is kept: upstream exits with a
        // fatal error there (main.c), the board keeps the clients safe instead
        f.lb_from_rule = d._lbRule.ignorelb && lowBatteryMethod(d) != LowBatteryMethod::NONE;

        const bool acPresent = flagSet(d, "ups.status.ac_present");
        const bool dischrg = flagSet(d, "ups.status.discharging");
        const bool good = flagSet(d, "ups.status.good");
        const bool charging = flagSet(d, "ups.status.charging");
        const String* chargeValue = d.find("battery.charge");
        const float batteryCharge = chargeValue ? chargeValue->toFloat() : -1.0f;

        // OL/OB comes from ACPresent (NUT online_info), as in usbhid-ups ups_status_set():
        // Discharging only adds DISCHRG, so AC present while discharging is "OL DISCHRG",
        // the upstream default without onlinedischarge_onbattery (APC BGM2200, issue #98).
        // PresentStatus.Good says the UPS works, not that it is on mains: Eaton keeps it at 1
        // on battery (NUT mge-hid maps it to off_info), which gave "OL OB". It only stands in
        // for ACPresent on devices without it, and never while discharging. Without ACPresent
        // Discharging means OB, as upstream ("does not report a power state, but it is
        // discharging - assuming it is on battery").
        const bool hasAc = d.find("ups.status.ac_present") != nullptr;
        const bool online = hasAc ? acPresent : (good && !dischrg);
        // Extended PresentStatus flags are internal bits in usbhid-ups, exactly
        // like lowbatt/dischrg/chrg: ups_status_set() derives standard NUT tokens
        // from them and never publishes the raw flags. We mirror that here.
        const bool depleted = flagSet(d, "ups.status.depleted");
        const bool timeLimitExpired = flagSet(d, "ups.status.remaining_time_limit_expired");
        const bool noBattery = flagSet(d, "ups.status.no_battery");

        // Token order of ups_status_set() (usbhid-ups.c:2691-3010): CAL, OL/OB, DISCHRG, CHRG,
        // LB, OVER, RB, TRIM, BOOST, BYPASS, OFF (US-107). Calibration comes first upstream,
        // since it looks like OFF or OB on many devices (usbhid-ups.c:2703-2711).
        if (flagSet(d, "ups.status.cal")) f.tokens |= UPSStatusFlags::CAL;
        // OL and OB exclude each other here: upstream writes OB first when a device reports
        // both, which this function never produces.
        if (online) f.tokens |= UPSStatusFlags::OL;
        if (hasAc ? !acPresent : dischrg) f.tokens |= UPSStatusFlags::OB;
        // DEPLETED suppresses DISCHRG, as upstream: DISCHRG && !DEPLETED.
        if (dischrg && !depleted) f.tokens |= UPSStatusFlags::DISCHRG; // from the Discharging usage, as usbhid-ups

        // CHRG is qualified by FullyCharged when the device reports it: present
        // and false (notfullycharged) shows CHRG, present and true hides it.
        // Absent, fall back to battery.charge in (0, 100), as upstream. The flag
        // only qualifies an active charging state, it does not create one.
        if (charging) {
            if (d.find("ups.status.fully_charged")) {
                if (!flagSet(d, "ups.status.fully_charged")) f.tokens |= UPSStatusFlags::CHRG;
            } else if (batteryCharge > 0.0f && batteryCharge < 100.0f) {
                f.tokens |= UPSStatusFlags::CHRG;
            }
        }

        // LB covers lowbatt, timelimitexp and shutdownimm, as upstream
        // (LOWBATT | TIMELIMITEXP | SHUTDOWNIMM). ShutdownImminent never gives FSD:
        // only the upsmon primary sets it, and upsmon shuts down on FSD even on
        // mains (issue #65). With ignorelb, LB comes from the comparison of lowBatteryFromRule().
        const bool shutdownImminent = flagSet(d, "ups.status.shutdown_imminent");
        const bool upsLowBattery = flagSet(d, "ups.status.battery_low") || timeLimitExpired || shutdownImminent;
        if (f.lb_from_rule ? lowBatteryFromRule(d) : upsLowBattery) f.tokens |= UPSStatusFlags::LB;

        if (flagSet(d, "ups.status.overload")) f.tokens |= UPSStatusFlags::OVER;
        // RB covers replacebatt and nobattery, as upstream (REPLACEBATT | NOBATTERY).
        if (flagSet(d, "ups.status.replace_battery") || noBattery) f.tokens |= UPSStatusFlags::RB;
        if (flagSet(d, "ups.status.trim")) f.tokens |= UPSStatusFlags::TRIM;
        if (flagSet(d, "ups.status.boost")) f.tokens |= UPSStatusFlags::BOOST;
        // ups.status.bypass is the BYPASS bit of nutdrv_qx (US-133): the same token, without
        // the "bypass mode" alarms of bypassauto/bypassman, which ups_alarm_set() of
        // nutdrv_qx does not have (nutdrv_qx.c:4786-4794)
        if (flagSet(d, "ups.status.bypassauto") || flagSet(d, "ups.status.bypassman") ||
            flagSet(d, "ups.status.bypass")) f.tokens |= UPSStatusFlags::BYPASS;
        // ups.status.ecomode / essmode give no token: upstream puts ECO and ESS in
        // experimental.ups.mode.buzzwords (buzzmode_set), out of US-107.
        if (flagSet(d, "ups.status.off")) f.tokens |= UPSStatusFlags::OFF;
        // FSD bit of nutdrv_qx (US-133): ups_status_set() writes the FSD token
        // (nutdrv_qx.c:4834-4836). No HID table writes ups.status.fsd: for the HID drivers
        // ShutdownImminent stays LB, never FSD (issue #65).
        if (flagSet(d, "ups.status.fsd")) f.tokens |= UPSStatusFlags::FSD;
        // CommunicationLost is an internal fault bit upstream (commfault ->
        // ups.alarm), not a status token: COMM_LOST is not NUT vocabulary (issue #65).
        // Every table reads it as commfault (US-079: genericHid2Nut() too).

        // ALARM while ups.alarm is published, as status_commit() with alarm_active
        if (d.find("ups.alarm")) f.tokens |= UPSStatusFlags::ALARM;
        return f;
    }

    static String computeUPSStatusString(const UPSData& d) {
        static const struct { uint16_t token; const char* text; } order[] = {
            { UPSStatusFlags::CAL, "CAL" }, { UPSStatusFlags::OL, "OL" }, { UPSStatusFlags::OB, "OB" },
            { UPSStatusFlags::DISCHRG, "DISCHRG" }, { UPSStatusFlags::CHRG, "CHRG" },
            { UPSStatusFlags::LB, "LB" }, { UPSStatusFlags::OVER, "OVER" }, { UPSStatusFlags::RB, "RB" },
            { UPSStatusFlags::TRIM, "TRIM" }, { UPSStatusFlags::BOOST, "BOOST" },
            { UPSStatusFlags::BYPASS, "BYPASS" }, { UPSStatusFlags::OFF, "OFF" }, { UPSStatusFlags::FSD, "FSD" },
        };
        const UPSStatusFlags f = statusFlags(d);
        String status = "";
        // ALARM leads when ups.alarm is published, as status_commit() with alarm_active
        // (dstate.c:2315-2321): "ALARM" alone when no other token is set
        if (f.has(UPSStatusFlags::ALARM)) status += "ALARM ";
        // Upstream nutdrv_qx writes CAL after OFF; here CAL stays first, in the usbhid-ups
        // order (same tokens)
        for (const auto& t : order) {
            // ignorelb (US-158): LB after the other tokens, as the snprintfcat(" LB") of status_commit()
            if (t.token == UPSStatusFlags::LB && f.lb_from_rule) continue;
            if (f.has(t.token)) {
                status += t.text;
                status += ' ';
            }
        }
        if (f.lb_from_rule && f.has(UPSStatusFlags::LB)) status += "LB ";
        status.trim();
        if (status.length() == 0) status = "Unknown";
        return status;
    }

    /**
     * ups.alarm as usbhid-ups builds it (US-107): the texts of the vendor ups.alarm rows,
     * applied during hid_ups_walk() (usbhid-ups.c:3194), then those of ups_alarm_set()
     * (usbhid-ups.c:2606-2644) in its order, separated by a space as alarm_set()
     * (dstate.c:2370). Empty when no alarm is active. CommunicationLost
     * is ups.status.commfault in every table (US-079).
     */
    static void alarmText(const UPSData& d, const String& vendor, String& out) {
        static const struct { const char* key; const char* text; } bits[] = {
            { "ups.status.replace_battery", "Replace battery!" },
            { "ups.status.shutdown_imminent", "Shutdown imminent!" },
            // FSD of nutdrv_qx: ups_alarm_set() after RB (nutdrv_qx.c:4786-4794, US-133)
            { "ups.status.fsd", "Shutdown imminent!" },
            { "ups.status.fanfail", "Fan failure!" },
            { "ups.status.no_battery", "No battery installed!" },
            { "ups.status.battvoltlo", "Battery voltage too low!" },
            { "ups.status.battvolthi", "Battery voltage too high!" },
            { "ups.status.chargerfail", "Battery charger fail!" },
            { "ups.status.overheat", "Temperature too high!" },
            { "ups.status.commfault", "Internal UPS fault!" },
            { "ups.status.awaitingpower", "Awaiting power!" },
            { "ups.status.bypassauto", "Automatic bypass mode!" },
            { "ups.status.bypassman", "Manual bypass mode!" },
        };
        out = vendor;
        for (const auto& b : bits) {
            if (!flagSet(d, b.key)) continue;
            if (out.length() > 0) out += ' ';
            out += b.text;
        }
    }

    // input.transfer.reason of ups_status_set() (usbhid-ups.c:2695-2701), nullptr when the
    // variable must not exist (US-107)
    static const char* transferReason(const UPSData& d) {
        if (flagSet(d, "ups.status.vrange")) return "input voltage out of range";
        if (flagSet(d, "ups.status.frange")) return "input frequency out of range";
        return nullptr;
    }

    // Publishes or removes ups.alarm and input.transfer.reason, writing only what changed
    // (alarm_commit(), US-107): no String is built and nothing is written while no alarm is
    // active and nothing changes (ADR 0007)
    void applyAlarmVariables(const String& vendor) {
        String text;
        alarmText(*this, vendor, text);
        if (text.length() == 0) {
            if (find("ups.alarm")) remove("ups.alarm");
        } else if (!valueEquals("ups.alarm", text)) {
            set("ups.alarm", text);
        }
        const char* reason = transferReason(*this);
        const String* current = find("input.transfer.reason");
        if (!reason) {
            if (current) remove("input.transfer.reason");
        } else if (!current || !(*current == reason)) {
            set("input.transfer.reason", reason);
        }
    }

    // The device measures or computes ups.realpower (ActivePower, eaton_compute_realpower_info):
    // updateRealPower() never estimates it, so the estimate does not overwrite the value of the
    // device. An estimate already written is removed: from now on the key belongs to the device
    void markRealPowerMeasured() {
        if (_realPowerEstimated && find("ups.realpower")) remove("ups.realpower");
        _realPowerEstimated = false;
        _realPowerMeasured = true;
        setRealPowerSource(RealPowerSource::NONE, 0.0f);
    }
    bool realPowerMeasured() const { return _realPowerMeasured; }

    // ups.realpower currently holds the estimate of updateRealPower()
    bool realPowerEstimated() const { return _realPowerEstimated; }

    // Source and nominal power of the last estimate, NONE and 0 without one (US-146 rework:
    // GET /api/ups-vars tells the page where the estimate comes from)
    RealPowerSource realPowerSource() const { return _realPowerSource; }
    float realPowerSourceNominal() const { return _realPowerSourceNominal; }

    // Nominal powers the user set as custom variables of the NUT Server tab (US-146, #128):
    // ups.realpower.nominal in W, ups.power.nominal in VA. Kept out of the keys: NUT clients
    // and the telemetry see them through the custom variable. Not finite or <= 0 means none.
    // True when one of them changed; the caller runs updateRealPower()
    bool setCustomPowerNominals(float real_w, float apparent_va) {
        if (!std::isfinite(real_w) || real_w <= 0.0f) real_w = 0.0f;
        if (!std::isfinite(apparent_va) || apparent_va <= 0.0f) apparent_va = 0.0f;
        bool changed = real_w != _customRealNominal || apparent_va != _customApparentNominal;
        _customRealNominal = real_w;
        _customApparentNominal = apparent_va;
        return changed;
    }

    // ups.realpower from the load and a nominal power, only for devices that neither measure
    // nor compute it (not an upstream value; US-075, US-146). Sources in order: the custom
    // ups.realpower.nominal, the one of the UPS, then the custom ups.power.nominal x 0.6 and
    // the one of the UPS x 0.6. The decimal load is kept and the result rounded to the watt
    // (10.4 % of 980 W = 102 W). Without a source an estimate already written is removed;
    // nothing is written while the value does not change (ADR 0007)
    void updateRealPower() {
        if (_realPowerMeasured) return;
        double watts = -1.0;
        const String* load_text = find("ups.load");
        double load = load_text ? (double)load_text->toFloat() : -1.0;
        if (load >= 0.0) {
            double ups_real = getFloat("ups.realpower.nominal");
            double ups_apparent = getFloat("ups.power.nominal");
            if (_customRealNominal > 0.0f) {
                watts = load * _customRealNominal / 100.0;
                setRealPowerSource(RealPowerSource::CUSTOM_W, _customRealNominal);
            } else if (ups_real > 0.0) {
                watts = load * ups_real / 100.0;
                setRealPowerSource(RealPowerSource::UPS_W, (float)ups_real);
            } else if (_customApparentNominal > 0.0f) {
                watts = load * _customApparentNominal * 0.6 / 100.0;
                setRealPowerSource(RealPowerSource::CUSTOM_VA, _customApparentNominal);
            } else if (ups_apparent > 0.0) {
                watts = load * ups_apparent * 0.6 / 100.0;
                setRealPowerSource(RealPowerSource::UPS_VA, (float)ups_apparent);
            }
        }
        if (watts < 0.0) {
            if (_realPowerEstimated && find("ups.realpower")) remove("ups.realpower");
            _realPowerEstimated = false;
            setRealPowerSource(RealPowerSource::NONE, 0.0f);
            return;
        }
        String value((long)std::lround(watts));
        if (!valueEquals("ups.realpower", value)) set("ups.realpower", value);
        _realPowerEstimated = true;
    }
};

#endif // UPS_DATA_H
