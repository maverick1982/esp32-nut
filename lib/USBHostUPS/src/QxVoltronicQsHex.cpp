/*
 * esp32-nut
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Contains code and data derived from Network UPS Tools (https://networkupstools.org/),
 * GPL-2.0-or-later, modified for esp32-nut in 2026.
 *
 * drivers/nutdrv_qx_voltronic-qs-hex.c:
 *   Copyright (C) 2014 Daniele Pezzini <hyouko@gmail.com>
 */

#include "QxProtocols.h"
#include "QxBlazerCommon.h"
#include "QxEngine.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Port of nut_repo/drivers/nutdrv_qx_voltronic-qs-hex.c (VOLTRONIC_QS_HEX_VERSION
// "Voltronic-QS-Hex 0.12"), in the order of that file; line numbers refer to it. The qx2nut
// table is a row by row copy of voltronic_qs_hex_qx2nut[] (64-121) with the columns of item_t
// without the runtime answer and value (QxTypes.h): info_type, info_flags, info_rw, command,
// answer_len, leading, from, to, dfl, qxflags, preprocess_command, preprocess_answer,
// preprocess. DEFAULT_ONDELAY "180" and DEFAULT_OFFDELAY "30" of nutdrv_qx.h. The testing
// table (voltronic_qs_hex_testing, 125-135) lives in test/mocks/QxTestingTables.h.
//
// item->value -> qx.value(), item->answer -> qx.answer(), item->qxflags of a row ->
// qx.clearFlags(), find_nut_info() -> qx.findNutInfo() (a row index, -1 when not found),
// dstate_delinfo() -> qx.delinfo(), qx_process() -> qx.process(), ups_infoval_set() ->
// qx.infovalSet(), snprintf_dynamic(value, len, fmt, "%x", v) -> snprintf(value, len, fmt, v)
// on the format of a static const row (test_dfl_formats_are_safe). The upsdebugx() messages
// are kept as comments, as in the other ports. blazer_makevartable_light() is not ported:
// options come from QxOptions (QxTypes.h).

/* == Ranges == */

/* Range for ups.delay.start */
static const QxInfoRw VOLTRONIC_QS_HEX_R_ONDELAY[] = {
    { "60", nullptr },
    { "599940", nullptr },
    { "", nullptr }
};

/* Range for ups.delay.shutdown */
static const QxInfoRw VOLTRONIC_QS_HEX_R_OFFDELAY[] = {
    { "12", nullptr },
    { "540", nullptr },
    { "", nullptr }
};

static int voltronicQsHexPreprocessQsAnswer(QxEngine& qx, const QxItem& item, int len);
static int voltronicQsHexProtocol(QxEngine& qx, const QxItem& item, char* value, size_t valuelen);
static int voltronicQsHexInputOutputVoltage(QxEngine& qx, const QxItem& item, char* value, size_t valuelen);
static int voltronicQsHexLoad(QxEngine& qx, const QxItem& item, char* value, size_t valuelen);
static int voltronicQsHexFrequency(QxEngine& qx, const QxItem& item, char* value, size_t valuelen);
static int voltronicQsHexBatteryVoltage(QxEngine& qx, const QxItem& item, char* value, size_t valuelen);
static int voltronicQsHexProcessRatingsBits(QxEngine& qx, const QxItem& item, char* value, size_t valuelen);

/* == qx2nut lookup table == */
static const QxItem VOLTRONIC_QS_HEX_QX2NUT[] = {

    /* Query UPS for protocol
     * > [M\r]
     * < [P\r]
     *    01
     *    0
     */

    { "ups.firmware.aux", 0, nullptr, "M\r", 2, 0, 0, 0, "PM-%s", QX_FLAG_STATIC, nullptr, nullptr, voltronicQsHexProtocol },

    /* Query UPS for status
     * > [QS\r]
     * < [#6C01 35 6C01 35 03 519A 1312D0 E6 1E 00001001\r]                    ('P' protocol, after being preprocessed)
     * < [#6901 6C 6802 6C 00 5FD7 12C000 E4 1E 00001001 00000010\r]           ('T' protocol, after being preprocessed)
     *    01234567890123456789012345678901234567890123456789012345
     *    0         1         2         3         4         5
     */

    { "input.voltage",            0, nullptr, "QS\r", 47, '#', 1,  7,  "%.1f", 0, nullptr, voltronicQsHexPreprocessQsAnswer, voltronicQsHexInputOutputVoltage },
    { "output.voltage",           0, nullptr, "QS\r", 47, '#', 9,  15, "%.1f", 0, nullptr, voltronicQsHexPreprocessQsAnswer, voltronicQsHexInputOutputVoltage },
    { "ups.load",                 0, nullptr, "QS\r", 47, '#', 17, 18, "%ld",  0, nullptr, voltronicQsHexPreprocessQsAnswer, voltronicQsHexLoad },
    { "output.frequency",         0, nullptr, "QS\r", 47, '#', 20, 30, "%.1f", 0, nullptr, voltronicQsHexPreprocessQsAnswer, voltronicQsHexFrequency },
    { "battery.voltage",          0, nullptr, "QS\r", 47, '#', 32, 36, "%.2f", 0, nullptr, voltronicQsHexPreprocessQsAnswer, voltronicQsHexBatteryVoltage },
    /* Status bits */
    { "ups.status",               0, nullptr, "QS\r", 47, '#', 38, 38, nullptr, QX_FLAG_QUICK_POLL, nullptr, voltronicQsHexPreprocessQsAnswer, blazerProcessStatusBits }, /* Utility Fail (Immediate) */
    { "ups.status",               0, nullptr, "QS\r", 47, '#', 39, 39, nullptr, QX_FLAG_QUICK_POLL, nullptr, voltronicQsHexPreprocessQsAnswer, blazerProcessStatusBits }, /* Battery Low */
    { "ups.status",               0, nullptr, "QS\r", 47, '#', 40, 40, nullptr, QX_FLAG_QUICK_POLL, nullptr, voltronicQsHexPreprocessQsAnswer, blazerProcessStatusBits }, /* Bypass/Boost or Buck Active */
    { "ups.alarm",                0, nullptr, "QS\r", 47, '#', 41, 41, nullptr, 0,                  nullptr, voltronicQsHexPreprocessQsAnswer, blazerProcessStatusBits }, /* UPS Failed */
    { "ups.type",                 0, nullptr, "QS\r", 47, '#', 42, 42, "%s",    QX_FLAG_STATIC,     nullptr, voltronicQsHexPreprocessQsAnswer, blazerProcessStatusBits }, /* UPS Type */
    { "ups.status",               0, nullptr, "QS\r", 47, '#', 43, 43, nullptr, QX_FLAG_QUICK_POLL, nullptr, voltronicQsHexPreprocessQsAnswer, blazerProcessStatusBits }, /* Test in Progress */
    { "ups.status",               0, nullptr, "QS\r", 47, '#', 44, 44, nullptr, QX_FLAG_QUICK_POLL, nullptr, voltronicQsHexPreprocessQsAnswer, blazerProcessStatusBits }, /* Shutdown Active */
    { "ups.beeper.status",        0, nullptr, "QS\r", 47, '#', 45, 45, "%s",    0,                  nullptr, voltronicQsHexPreprocessQsAnswer, blazerProcessStatusBits }, /* Beeper status */
    /* Ratings bits */
    { "output.frequency.nominal", 0, nullptr, "QS\r", 56, '#', 47, 47, "%.1f",  QX_FLAG_SKIP,       nullptr, voltronicQsHexPreprocessQsAnswer, voltronicQsHexProcessRatingsBits },
    { "battery.voltage.nominal",  0, nullptr, "QS\r", 56, '#', 48, 49, "%.1f",  QX_FLAG_SKIP,       nullptr, voltronicQsHexPreprocessQsAnswer, voltronicQsHexProcessRatingsBits },
    /* reserved.1 (50) and reserved.2 (51): commented out upstream */
    { "output.voltage.nominal",   0, nullptr, "QS\r", 56, '#', 52, 54, "%.1f",  QX_FLAG_SKIP,       nullptr, voltronicQsHexPreprocessQsAnswer, voltronicQsHexProcessRatingsBits },

    /* Instant commands */
    { "beeper.toggle",            0, nullptr, "Q\r",        0, 0, 0, 0, nullptr, QX_FLAG_CMD,                nullptr, nullptr, nullptr },
    { "load.off",                 0, nullptr, "S00R0000\r", 0, 0, 0, 0, nullptr, QX_FLAG_CMD,                nullptr, nullptr, nullptr },
    { "load.on",                  0, nullptr, "C\r",        0, 0, 0, 0, nullptr, QX_FLAG_CMD,                nullptr, nullptr, nullptr },
    { "shutdown.return",          0, nullptr, "S%s\r",      0, 0, 0, 0, nullptr, QX_FLAG_CMD,                nullptr, nullptr, blazerProcessCommand },
    { "shutdown.stayoff",         0, nullptr, "S%sR0000\r", 0, 0, 0, 0, nullptr, QX_FLAG_CMD,                nullptr, nullptr, blazerProcessCommand },
    { "shutdown.stop",            0, nullptr, "C\r",        0, 0, 0, 0, nullptr, QX_FLAG_CMD,                nullptr, nullptr, nullptr },
    { "test.battery.start.quick", 0, nullptr, "T\r",        0, 0, 0, 0, nullptr, QX_FLAG_CMD | QX_FLAG_SKIP, nullptr, nullptr, nullptr },

    /* Server-side settable vars */
    { "ups.delay.start",    QX_ST_FLAG_RW, VOLTRONIC_QS_HEX_R_ONDELAY,  nullptr, 0, 0, 0, 0, "180", QX_FLAG_ABSENT | QX_FLAG_SETVAR | QX_FLAG_RANGE, nullptr, nullptr, blazerProcessSetvar },
    { "ups.delay.shutdown", QX_ST_FLAG_RW, VOLTRONIC_QS_HEX_R_OFFDELAY, nullptr, 0, 0, 0, 0, "30",  QX_FLAG_ABSENT | QX_FLAG_SETVAR | QX_FLAG_RANGE, nullptr, nullptr, blazerProcessSetvar },

    /* End of structure. */
    { nullptr, 0, nullptr, nullptr, 0, 0, 0, 0, nullptr, 0, nullptr, nullptr, nullptr }
};

/* == Support functions == */

/* This function allows the subdriver to "claim" a device: return 1 if the device is supported
 * by this subdriver, else 0. (142-182) */
static bool voltronicQsHexClaim(QxEngine& qx) {
    /* We need at least M and QS to run this subdriver */

    /* UPS Protocol */
    int item = qx.findNutInfo("ups.firmware.aux", 0, 0);

    /* Don't know what happened */
    if (item < 0) return false;

    /* No reply/Unable to get value */
    if (qx.process(item)) return false;

    /* Unable to process value/Protocol not supported */
    if (qx.infovalSet(item) != 1) return false;

    item = qx.findNutInfo("input.voltage", 0, 0);

    /* Don't know what happened */
    if (item < 0) {
        qx.delinfo("ups.firmware.aux");
        return false;
    }

    /* No reply/Unable to get value */
    if (qx.process(item)) {
        qx.delinfo("ups.firmware.aux");
        return false;
    }

    /* Unable to process value */
    if (qx.infovalSet(item) != 1) {
        qx.delinfo("ups.firmware.aux");
        return false;
    }

    return true;
}

/* Subdriver-specific initups (185-188): blazer_initups_light() on the table of the engine,
 * so the subdriver_t below takes blazerInitupsLight directly */

/* == Answer preprocess functions == */

// snprintfcat(): appends to dst, truncated to size as snprintf()
static void snprintfcat(char* dst, size_t size, const char* fmt, ...) {
    size_t len = strlen(dst);
    if (len >= size) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(dst + len, size - len, fmt, ap);
    va_end(ap);
}

/* Transform a char into its binary form (as an int) (282-299) */
static int voltronicQsHexCharToBinary(const unsigned char value) {
    unsigned char remainder = value;
    int ret = 0, power = 1;

    while (remainder) {
        if (remainder & 1) ret += power;

        power *= 10;
        remainder >>= 1;
    }

    return ret;
}

// One raw byte of token: hex, or binary in the status (10) and ratings (11) tokens
static void voltronicQsHexAppendByte(char* refined, size_t size, int token, unsigned char byte) {
    if (token != 10 && token != 11) {
        snprintfcat(refined, size, "%02x", byte);
    } else {
        snprintfcat(refined, size, "%08d", voltronicQsHexCharToBinary(byte));
    }
}

/* Preprocess the answer we got back from the UPS when queried with 'QS\r' (194-279) */
static int voltronicQsHexPreprocessQsAnswer(QxEngine& qx, const QxItem& item, int len) {
    (void)item;
    unsigned char* answer = reinterpret_cast<unsigned char*>(qx.answer());
    int i, token;
    char refined[QX_SMALLBUF] = "";

    if (len <= 0) return len;

    if (answer[0] != '#') {
        // "wrong leading character"
        return -1;
    }

    snprintf(refined, sizeof(refined), "%s", "#");

    /* e.g.: item->answer = "#\x6C\x01 \x35 \x6C\x01 \x35 \x03 \x51\x9A \x28\x02\x12\xD0 \xE6 \x1E \x09\r" */

    for (i = 1, token = 1; i < len; i++) {

        /* New token */
        if (answer[i] == 0x20) {
            snprintfcat(refined, sizeof(refined), "%s", " ");
            token++;
            continue;
        }

        /* 'Unescape' raw data */
        if (i < len && answer[i] == 0x28) {

            switch (answer[i + 1]) {
            case 0x00: /* Escaped because: CR */
                snprintfcat(refined, sizeof(refined), "%02x", 0x0Du);
                break;
            case 0x01: /* Escaped because: XON */
                snprintfcat(refined, sizeof(refined), "%02x", 0x11u);
                break;
            case 0x02: /* Escaped because: XOFF */
                snprintfcat(refined, sizeof(refined), "%02x", 0x13u);
                break;
            case 0x03: /* Escaped because: LF */
                snprintfcat(refined, sizeof(refined), "%02x", 0x0Au);
                break;
            case 0x04: /* Escaped because: space */
                snprintfcat(refined, sizeof(refined), "%02x", 0x20u);
                break;
            default:
                voltronicQsHexAppendByte(refined, sizeof(refined), token, answer[i]);
                continue;
            }

            i++;
            continue;
        }

        /* Trailing CR */
        if (answer[i] == 0x0D) break;

        voltronicQsHexAppendByte(refined, sizeof(refined), token, answer[i]);
    }

    if (token < 10 || token > 11 || (token == 10 && strlen(refined) != 46) || (token == 11 && strlen(refined) != 55)) {
        // "noncompliant reply"
        return -1;
    }

    /* e.g.: item->answer = "#6C01 35 6C01 35 03 519A 1312D0 E6 1E 00001001" */
    return snprintf(qx.answer(), QX_SMALLBUF, "%s\r", refined);
}

/* == Preprocess functions == */

/* Protocol used by the UPS (305-342) */
static int voltronicQsHexProtocol(QxEngine& qx, const QxItem& item, char* value, size_t valuelen) {
    static const struct {
        const char* info_type;  /* info_type of the item to be unskipped */
        uint32_t flags;         /* qxflags that have to be set in the item */
        uint32_t noflags;       /* qxflags that have to be absent in the item */
    } itemsToBeUnskipped[] = {
        { "test.battery.start.quick", QX_FLAG_CMD, 0 },
        { "output.frequency.nominal", 0, 0 },
        { "battery.voltage.nominal",  0, 0 },
        { "output.voltage.nominal",   0, 0 },
        { nullptr, 0, 0 }
    };

    if (!QxEngine::equalsIgnoreCase(qx.value(), "P") && !QxEngine::equalsIgnoreCase(qx.value(), "T")) {
        // "invalid protocol"
        return -1;
    }

    snprintf(value, valuelen, item.dfl, qx.value());

    /* Unskip items supported only by devices that implement 'T' protocol */

    if (QxEngine::equalsIgnoreCase(qx.value(), "P")) return 0;

    for (int i = 0; itemsToBeUnskipped[i].info_type; i++) {
        int unskip = qx.findNutInfo(itemsToBeUnskipped[i].info_type, itemsToBeUnskipped[i].flags,
                                    itemsToBeUnskipped[i].noflags);
        /* Don't know what happened */
        if (unskip < 0) return -1;
        qx.clearFlags(unskip, QX_FLAG_SKIP);
    }

    return 0;
}

// The strspn() check of the value functions: hex digits (and the space between two tokens)
static bool voltronicQsHexIsHex(const char* value, const char* accept) {
    return strspn(value, accept) == strlen(value);
}

/* Input/Output voltage (345-362) */
static int voltronicQsHexInputOutputVoltage(QxEngine& qx, const QxItem& item, char* value, size_t valuelen) {
    long val;
    double ret;
    char* str_end;

    if (!voltronicQsHexIsHex(qx.value(), "0123456789ABCDEFabcdef ")) {
        // "non numerical value"
        return -1;
    }

    val = strtol(qx.value(), &str_end, 16) * strtol(str_end, nullptr, 16) / 51;
    ret = val / 256.0;

    snprintf(value, valuelen, item.dfl, ret);

    return 0;
}

/* Device load (365-375) */
static int voltronicQsHexLoad(QxEngine& qx, const QxItem& item, char* value, size_t valuelen) {
    if (!voltronicQsHexIsHex(qx.value(), "0123456789ABCDEFabcdef")) {
        // "non numerical value"
        return -1;
    }

    snprintf(value, valuelen, item.dfl, strtol(qx.value(), nullptr, 16));

    return 0;
}

/* Output frequency (378-397) */
static int voltronicQsHexFrequency(QxEngine& qx, const QxItem& item, char* value, size_t valuelen) {
    double val1, val2, ret;
    char* str_end;

    if (!voltronicQsHexIsHex(qx.value(), "0123456789ABCDEFabcdef ")) {
        // "non numerical value"
        return -1;
    }

    val1 = strtol(qx.value(), &str_end, 16);
    val2 = strtol(str_end, nullptr, 16);

    ret = val2 / val1;
    ret = ret > 99.9 ? 99.9 : ret;

    snprintf(value, valuelen, item.dfl, ret);

    return 0;
}

/* Battery voltage (400-418) */
static int voltronicQsHexBatteryVoltage(QxEngine& qx, const QxItem& item, char* value, size_t valuelen) {
    long val1, val2;
    double val3;
    char* str_end;

    if (!voltronicQsHexIsHex(qx.value(), "0123456789ABCDEFabcdef ")) {
        // "non numerical value"
        return -1;
    }

    val1 = strtol(qx.value(), &str_end, 16);
    val2 = strtol(str_end, nullptr, 16);
    val3 = (val1 * val2) / 510.0;

    snprintf(value, valuelen, item.dfl, val3);

    return 0;
}

/* Ratings bits (421-486) */
static int voltronicQsHexProcessRatingsBits(QxEngine& qx, const QxItem& item, char* value, size_t valuelen) {
    long val;
    double ret;

    if (!voltronicQsHexIsHex(qx.value(), "01")) {
        // "unexpected value"
        return -1;
    }

    val = strtol(qx.value(), nullptr, 10);

    switch (item.from) {
    case 47: /* Nominal output frequency */
        if (val == 0) /* 0 -> 50 Hz */
            ret = 50;
        else /* 1 -> 60 Hz */
            ret = 60;
        break;
    case 48: /* Nominal battery voltage */
        if (val == 0) /*  0 -> 12 V */
            ret = 12;
        else if (val == 1) /*  1 -> 24 V */
            ret = 24;
        else if (val == 10) /* 10 -> 36 V */
            ret = 36;
        else /* 11 -> 48 V */
            ret = 48;
        break;
    /* case 50 and case 51: Reserved, commented out upstream */
    case 52: /* Nominal output voltage */
        switch (val) {
        case 0:
            ret = 110;
            break;
        case 1:
            ret = 120;
            break;
        case 10:
            ret = 220;
            break;
        case 11:
            ret = 230;
            break;
        case 100:
            ret = 240;
            break;
        default:
            /* Unknown */
            return -1;
        }
        break;
    default:
        /* Don't know what happened */
        return -1;
    }

    snprintf(value, valuelen, item.dfl, ret);

    return 0;
}

/* == Subdriver interface == (489-500) */
const QxSubdriver QX_VOLTRONIC_QS_HEX = {
    "Voltronic-QS-Hex 0.12",
    voltronicQsHexClaim,
    VOLTRONIC_QS_HEX_QX2NUT,
    blazerInitupsLight,
    nullptr,
    nullptr,
    "N\r",
    nullptr,
};
