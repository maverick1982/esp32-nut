/*
 * esp32-nut
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Contains code and data derived from Network UPS Tools (https://networkupstools.org/),
 * GPL-2.0-or-later, modified for esp32-nut in 2026.
 *
 * drivers/nutdrv_qx_voltronic-qs-hex.c:
 *   Copyright (C) 2016 Daniele Pezzini <hyouko@gmail.com>
 */

#include "QxProtocols.h"
#include "QxBlazerCommon.h"
#include "QxEngine.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Preprocess the raw binary QS\r answer into the ASCII hex/bitstring format:
 * Raw (P): # <AB:2B> ' ' <C:1B> ' ' <DE:2B> ' ' <F:1B> ' ' <G:1B> ' ' <HI:2B> ' ' <JKL:3B> ' ' <M:1B> ' ' <N:1B> ' ' <O:1B> \r
 * Raw (T): same 10 tokens + ' ' <P:4B> \r
 * Escape sequences in raw bytes: 0x28 0x00->0x0D, 0x28 0x01->0x11, 0x28 0x02->0x13, 0x28 0x03->0x0A, 0x28 0x04->0x20
 * Decoded text: #XXXX XX XXXX XX XX XXXX XXXXXX XX XX BBBBBBBB (46 chars) or + " XXXXXXXX" (55 chars)
 */
static int qsHexPreprocessAnswer(QxEngine& qx, const QxItem& item, int len) {
    (void)item;
    char* ans = qx.answer();
    if (len < 1 || ans[0] != '#') return -1;

    const uint8_t* raw = reinterpret_cast<const uint8_t*>(ans);
    static const uint8_t escapeMap[5] = { 0x0D, 0x11, 0x13, 0x0A, 0x20 };

    char decoded[64];
    int pos = 0;
    decoded[pos++] = '#';

    int tokens = 0;
    int i = 1;
    while (i < len && raw[i] != '\r' && raw[i] != '\0') {
        if (tokens > 0) {
            if (pos >= (int)sizeof(decoded) - 1) return -1;
            decoded[pos++] = ' ';
        }

        uint8_t tok[8];
        int tlen = 0;
        while (i < len && raw[i] != ' ' && raw[i] != '\r' && raw[i] != '\0') {
            if (tlen >= (int)sizeof(tok)) return -1;
            if (raw[i] == 0x28 && i + 1 < len && raw[i + 1] <= 0x04) {
                tok[tlen++] = escapeMap[raw[i + 1]];
                i += 2;
            } else {
                tok[tlen++] = raw[i];
                i++;
            }
        }

        if (tlen == 0) return -1;

        if (tokens == 9) {
            if (tlen != 1 || pos + 8 >= (int)sizeof(decoded)) return -1;
            uint8_t st = tok[0];
            for (int b = 7; b >= 0; b--) {
                decoded[pos++] = (st & (1U << b)) ? '1' : '0';
            }
        } else {
            for (int j = 0; j < tlen; j++) {
                if (pos + 2 >= (int)sizeof(decoded)) return -1;
                pos += snprintf(decoded + pos, sizeof(decoded) - pos, "%02x", tok[j]);
            }
        }

        tokens++;
        if (i < len && raw[i] == ' ') {
            i++;
        }
    }

    if (tokens != 10 && tokens != 11) return -1;
    if (pos != 46 && pos != 55) return -1;

    decoded[pos] = '\0';
    if ((size_t)pos >= QX_SMALLBUF) return -1;
    memcpy(ans, decoded, (size_t)pos + 1);
    return pos;
}

static bool parseHexToken(const char* s, unsigned long& out, char expectedEnd = '\0') {
    if (!s || !*s) return false;
    errno = 0;
    char* end = nullptr;
    unsigned long v = strtoul(s, &end, 16);
    if (errno != 0 || end == s || *end != expectedEnd) return false;
    out = v;
    return true;
}

static int voltronicQsHexInputOutputVoltage(QxEngine& qx, const QxItem& item, char* value, size_t valuelen) {
    unsigned long raw = 0;
    if (!parseHexToken(qx.value(), raw)) return -1;

    double val = (double)raw;
    if (strcmp(item.info_type, "input.voltage") == 0) {
        unsigned long c = 0;
        if (!parseHexToken(qx.answer() + 6, c, ' ')) return -1;
        val = val * (double)c / 51.0 / 256.0;
    } else if (strcmp(item.info_type, "output.voltage") == 0) {
        unsigned long f = 0;
        if (!parseHexToken(qx.answer() + 14, f, ' ')) return -1;
        val = val * (double)f / 51.0 / 256.0;
    }

    snprintf(value, valuelen, item.dfl ? item.dfl : "%.1f", val);
    return 0;
}

static int voltronicQsHexLoad(QxEngine& qx, const QxItem& item, char* value, size_t valuelen) {
    unsigned long g = 0;
    if (!parseHexToken(qx.value(), g)) return -1;
    snprintf(value, valuelen, item.dfl ? item.dfl : "%.0f", (double)g);
    return 0;
}

static int voltronicQsHexFrequency(QxEngine& qx, const QxItem& item, char* value, size_t valuelen) {
    unsigned long hi = 0;
    unsigned long jkl = 0;
    if (!parseHexToken(qx.value(), hi)) return -1;
    if (!parseHexToken(qx.answer() + 25, jkl, ' ')) return -1;
    if (hi == 0) return -1;

    double val = (double)jkl / (double)hi;
    if (val > 99.9) val = 99.9;
    snprintf(value, valuelen, item.dfl ? item.dfl : "%.1f", val);
    return 0;
}

static int voltronicQsHexBatteryVoltage(QxEngine& qx, const QxItem& item, char* value, size_t valuelen) {
    unsigned long raw = 0;
    if (!parseHexToken(qx.value(), raw)) return -1;

    double val = (double)raw;
    if (strcmp(item.info_type, "battery.voltage") == 0) {
        unsigned long n = 0;
        if (!parseHexToken(qx.answer() + 35, n, ' ')) return -1;
        val = val * (double)n / 510.0;
    }

    snprintf(value, valuelen, item.dfl ? item.dfl : "%.2f", val);
    return 0;
}

static int voltronicQsHexProtocol(QxEngine& qx, const QxItem& item, char* value, size_t valuelen) {
    (void)item;
    const char* val = qx.value();
    if (!val || ((val[0] != 'P' && val[0] != 'T') || (val[1] != '\0' && val[1] != '\r'))) {
        return -1;
    }
    snprintf(value, valuelen, "%c", val[0]);

    if (val[0] == 'T') {
        for (size_t i = 0; i < qx.rowCount(); i++) {
            if (qx.flags((int)i) & QX_FLAG_SKIP) {
                qx.clearFlags((int)i, QX_FLAG_SKIP);
            }
        }
    }
    return 0;
}

static bool voltronicQsHexClaim(QxEngine& qx) {
    int item = qx.findNutInfo("ups.firmware.aux", 0, 0);
    if (item >= 0 && qx.process(item) == 0) {
        qx.infovalSet(item);
    }

    if (!blazerClaimLight(qx)) {
        qx.delinfo("ups.firmware.aux");
        return false;
    }
    return true;
}

static const QxItem VOLTRONIC_QS_HEX_QX2NUT[] = {
    { "ups.firmware.aux", 0, nullptr, "M\r", 0, 0, 0, 1, "%s", QX_FLAG_STATIC, nullptr, nullptr, voltronicQsHexProtocol },

    // Decoded: #XXXX XX XXXX XX XX XXXX XXXXXX XX XX BBBBBBBB
    //          0123456789012345678901234567890123456789012345
    { "input.voltage",           0, nullptr, "QS\r", 27, '#', 1,  4,  "%.1f", 0,                               nullptr, qsHexPreprocessAnswer, voltronicQsHexInputOutputVoltage },
    { "input.voltage.nominal",   0, nullptr, "QS\r", 27, '#', 6,  7,  "%.0f", QX_FLAG_STATIC | QX_FLAG_SKIP,   nullptr, qsHexPreprocessAnswer, voltronicQsHexInputOutputVoltage },
    { "output.voltage",          0, nullptr, "QS\r", 27, '#', 9,  12, "%.1f", 0,                               nullptr, qsHexPreprocessAnswer, voltronicQsHexInputOutputVoltage },
    { "output.voltage.nominal",  0, nullptr, "QS\r", 27, '#', 14, 15, "%.0f", QX_FLAG_STATIC | QX_FLAG_SKIP,   nullptr, qsHexPreprocessAnswer, voltronicQsHexInputOutputVoltage },
    { "ups.load",                0, nullptr, "QS\r", 27, '#', 17, 18, "%.0f", 0,                               nullptr, qsHexPreprocessAnswer, voltronicQsHexLoad },
    { "output.frequency",        0, nullptr, "QS\r", 27, '#', 20, 23, "%.1f", 0,                               nullptr, qsHexPreprocessAnswer, voltronicQsHexFrequency },
    { "battery.voltage",         0, nullptr, "QS\r", 27, '#', 32, 33, "%.2f", 0,                               nullptr, qsHexPreprocessAnswer, voltronicQsHexBatteryVoltage },
    { "battery.voltage.nominal", 0, nullptr, "QS\r", 27, '#', 35, 36, "%.0f", QX_FLAG_STATIC | QX_FLAG_SKIP,   nullptr, qsHexPreprocessAnswer, voltronicQsHexBatteryVoltage },

    /* Status bits (positions 38..45 in decoded string) */
    { "ups.status",        0, nullptr, "QS\r", 27, '#', 38, 38, nullptr, QX_FLAG_QUICK_POLL, nullptr, qsHexPreprocessAnswer, blazerProcessStatusBits },
    { "ups.status",        0, nullptr, "QS\r", 27, '#', 39, 39, nullptr, QX_FLAG_QUICK_POLL, nullptr, qsHexPreprocessAnswer, blazerProcessStatusBits },
    { "ups.status",        0, nullptr, "QS\r", 27, '#', 40, 40, nullptr, QX_FLAG_QUICK_POLL, nullptr, qsHexPreprocessAnswer, blazerProcessStatusBits },
    { "ups.alarm",         0, nullptr, "QS\r", 27, '#', 41, 41, nullptr, 0,                  nullptr, qsHexPreprocessAnswer, blazerProcessStatusBits },
    { "ups.type",          0, nullptr, "QS\r", 27, '#', 42, 42, "%s",    QX_FLAG_STATIC,     nullptr, qsHexPreprocessAnswer, blazerProcessStatusBits },
    { "ups.status",        0, nullptr, "QS\r", 27, '#', 43, 43, nullptr, QX_FLAG_QUICK_POLL, nullptr, qsHexPreprocessAnswer, blazerProcessStatusBits },
    { "ups.status",        0, nullptr, "QS\r", 27, '#', 44, 44, nullptr, QX_FLAG_QUICK_POLL, nullptr, qsHexPreprocessAnswer, blazerProcessStatusBits },
    { "ups.beeper.status", 0, nullptr, "QS\r", 27, '#', 45, 45, "%s",    0,                  nullptr, qsHexPreprocessAnswer, blazerProcessStatusBits },

    /* Instant commands */
    { "beeper.toggle",           0, nullptr, "Q\r",        0, 0, 0, 0, nullptr, QX_FLAG_CMD,                nullptr, nullptr, nullptr },
    { "load.off",                0, nullptr, "S00R0000\r", 0, 0, 0, 0, nullptr, QX_FLAG_CMD,                nullptr, nullptr, nullptr },
    { "load.on",                 0, nullptr, "C\r",        0, 0, 0, 0, nullptr, QX_FLAG_CMD,                nullptr, nullptr, nullptr },
    { "shutdown.return",         0, nullptr, "S%s\r",      0, 0, 0, 0, nullptr, QX_FLAG_CMD,                nullptr, nullptr, blazerProcessCommand },
    { "shutdown.stayoff",        0, nullptr, "S%sR0000\r", 0, 0, 0, 0, nullptr, QX_FLAG_CMD,                nullptr, nullptr, blazerProcessCommand },
    { "shutdown.stop",           0, nullptr, "C\r",        0, 0, 0, 0, nullptr, QX_FLAG_CMD,                nullptr, nullptr, nullptr },
    { "test.battery.start.quick",0, nullptr, "T\r",        0, 0, 0, 0, nullptr, QX_FLAG_CMD | QX_FLAG_SKIP, nullptr, nullptr, nullptr },

    /* End of structure. */
    { nullptr, 0, nullptr, nullptr, 0, 0, 0, 0, nullptr, 0, nullptr, nullptr, nullptr }
};

const QxSubdriver QX_VOLTRONIC_QS_HEX = {
    "Voltronic-QS-Hex 0.10",
    voltronicQsHexClaim,
    VOLTRONIC_QS_HEX_QX2NUT,
    blazerInitupsLight,
    nullptr,
    "ACK",
    nullptr,
    nullptr,
    true,
};
