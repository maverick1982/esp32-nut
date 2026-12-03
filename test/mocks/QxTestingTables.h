/*
 * esp32-nut
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Contains code and data derived from Network UPS Tools (https://networkupstools.org/),
 * GPL-2.0-or-later, modified for esp32-nut in 2026.
 *
 * drivers/nutdrv_qx_megatec.c:
 *   Copyright (C) 2013 Daniele Pezzini <hyouko@gmail.com>
 *
 * drivers/nutdrv_qx_megatec-old.c:
 *   Copyright (C) 2013 Daniele Pezzini <hyouko@gmail.com>
 *
 * drivers/nutdrv_qx_mustek.c:
 *   Copyright (C) 2013 Daniele Pezzini <hyouko@gmail.com>
 *
 * drivers/nutdrv_qx_zinto.c:
 *   Copyright (C) 2013 Daniele Pezzini <hyouko@gmail.com>
 *
 * drivers/nutdrv_qx_hunnox.c:
 *   Copyright (C) 2013 Daniele Pezzini <hyouko@gmail.com>
 *                 2020 Mariano Jan https://marianojan.com
 *
 * drivers/nutdrv_qx_innovatae.c:
 *   Copyright (C) 2025 Viktor Drobot <linux776@gmail.com>
 */

#ifndef QX_TESTING_TABLES_H
#define QX_TESTING_TABLES_H

#include "QxTestingTransport.h"

// The testing_t tables of the ported Q* protocols (#ifdef TESTING in each
// nut_repo/drivers/nutdrv_qx_<name>.c), copied as they are. Shared by test_qx_protocols
// (replay of each protocol) and test_qx_probe (a fake UPS of each kind for the probing).

// megatec_testing[], nut_repo/drivers/nutdrv_qx_megatec.c:118-133
static const QxTesting MEGATEC_TESTING[] = {
    { "Q1\r", "(215.0 195.0 230.0 014 49.0 22.7 30.0 00000000\r", -1 },
    { "F\r", "#230.0 000 024.0 50.0\r", -1 },
    { "I\r", "#NOT_A_LIVE_UPS  TESTING    TESTING   \r", -1 },
    { "Q\r", "", -1 },
    { "S03\r", "", -1 },
    { "C\r", "", -1 },
    { "S02R0005\r", "", -1 },
    { "S.5R0000\r", "", -1 },
    { "T04\r", "", -1 },
    { "TL\r", "", -1 },
    { "T\r", "", -1 },
    { "CT\r", "", -1 },
    { nullptr, nullptr, 0 }
};

// q1_testing[], nut_repo/drivers/nutdrv_qx_q1.c:93-106
static const QxTesting Q1_TESTING[] = {
    { "Q1\r", "(215.0 195.0 230.0 014 49.0 22.7 30.0 00000000\r", -1 },
    { "Q\r", "", -1 },
    { "S03\r", "", -1 },
    { "C\r", "", -1 },
    { "S02R0005\r", "", -1 },
    { "S.5R0000\r", "", -1 },
    { "T04\r", "", -1 },
    { "TL\r", "", -1 },
    { "T\r", "", -1 },
    { "CT\r", "", -1 },
    { nullptr, nullptr, 0 }
};

// mustek_testing[], nut_repo/drivers/nutdrv_qx_mustek.c:102-116
static const QxTesting MUSTEK_TESTING[] = {
    { "QS\r", "(215.0 195.0 230.0 014 49.0 22.7 30.0 00000000\r", -1 },
    { "F\r", "#230.0 000 024.0 50.0\r", -1 },
    { "I\r", "#NOT_A_LIVE_UPS  TESTING    TESTING   \r", -1 },
    { "Q\r", "", -1 },
    { "S03\r", "", -1 },
    { "C\r", "", -1 },
    { "S02R0005\r", "", -1 },
    { "S.5R0000\r", "", -1 },
    { "T04\r", "", -1 },
    { "TL\r", "", -1 },
    { "T\r", "", -1 },
    { "CT\r", "", -1 },
    { nullptr, nullptr, 0 }
};

// voltronic_qs_hex_testing[] (TESTING build of the voltronic-qs-hex subdriver):
// M\r returns protocol "P", then blazer-claim-light with QS, then the blazer-common command set.
// Unlike the other protocols the QS answer is the raw binary form
// (# <AB:2B> ' ' <C:1B> ' ' ... ' ' <O:1B> \r), which qsHexPreprocessAnswer() requires to be
// at least 27 bytes long starting with '#': here 27 bytes (with answer_len = 27 so inner '\0'
// is preserved), decoding to "#8c03 0d 8c03 0d 0e 0131 01027b 16 0b 00 00000001".
static const QxTesting VOLTRONIC_QS_HEX_TESTING[] = {
    { "M\r", "P\r", -1 },
    { "QS\r", "\x23\x8C\x03\x20\x0D\x20\x8C\x03\x20\x0D\x20\x0E\x20\x01\x31\x20\x01\x02\x7B\x20\x16\x20\x0B\x20\x00\x01\x0D", 27 },
    { "Q\r", "", -1 },
    { "S03\r", "", -1 },
    { "C\r", "", -1 },
    { "S02R0005\r", "", -1 },
    { "S.5R0000\r", "", -1 },
    { nullptr, nullptr, 0 }
};

// megatec_old_testing[], nut_repo/drivers/nutdrv_qx_megatec-old.c:102-116
static const QxTesting MEGATEC_OLD_TESTING[] = {
    { "D\r", "(215.0 195.0 230.0 014 49.0 22.7 30.0 00000000\r", -1 },
    { "F\r", "#230.0 000 024.0 50.0\r", -1 },
    { "I\r", "#NOT_A_LIVE_UPS  TESTING    TESTING   \r", -1 },
    { "Q\r", "", -1 },
    { "S03\r", "", -1 },
    { "C\r", "", -1 },
    { "S02R0005\r", "", -1 },
    { "S.5R0000\r", "", -1 },
    { "T04\r", "", -1 },
    { "TL\r", "", -1 },
    { "T\r", "", -1 },
    { "CT\r", "", -1 },
    { nullptr, nullptr, 0 }
};

// zinto_testing[], nut_repo/drivers/nutdrv_qx_zinto.c:102-116
static const QxTesting ZINTO_TESTING[] = {
    { "Q1\r", "(215.0 195.0 230.0 014 49.0 22.7 30.0 00000000\r", -1 },
    { "F\r", "#230.0 000 024.0 50.0\r", -1 },
    { "FW?\r", "#NOT_A_LIVE_UPS  TESTING    TESTING   \r", -1 },
    { "Q\r", "", -1 },
    { "S03\r", "", -1 },
    { "C\r", "", -1 },
    { "S02R0005\r", "", -1 },
    { "S.5R0000\r", "", -1 },
    { "T04\r", "", -1 },
    { "TL\r", "", -1 },
    { "T\r", "", -1 },
    { "CT\r", "", -1 },
    { nullptr, nullptr, 0 }
};

// hunnox_testing[], nut_repo/drivers/nutdrv_qx_hunnox.c:130-146
static const QxTesting HUNNOX_TESTING[] = {
    { "Q1\r", "(215.0 195.0 230.0 014 49.0 22.7 30.0 00000000\r", -1 },
    { "F\r", "#230.0 000 024.0 50.0\r", -1 },
    { "FW?\r", "#NOT_A_LIVE_UPS  TESTING    TESTING   \r", -1 },
    { "Q\r", "", -1 },
    { "S03\r", "", -1 },
    { "C\r", "", -1 },
    { "S02R0005\r", "", -1 },
    { "S.5R0000\r", "", -1 },
    { "T04\r", "", -1 },
    { "TL\r", "", -1 },
    { "T\r", "", -1 },
    { "CT\r", "", -1 },
    { "BL\r", "BL100\r", -1 },
    { nullptr, nullptr, 0 }
};

// innovatae_testing[], nut_repo/drivers/nutdrv_qx_innovatae.c:112-126
static const QxTesting INNOVATAE_TESTING[] = {
    { "Q1\r", "(215.0 195.0 230.0 014 49.0 22.7 30.0 00000000\r", -1 },
    { "Q\r", "", -1 },
    { "F\r", "#230.0 004 024.0 50.0\r", -1 },
    { "I\r", "#222222222222222222222222222R1.00.48\r", -1 },
    { "S03\r", "", -1 },
    { "C\r", "", -1 },
    { "S02R0005\r", "", -1 },
    { "S.5R0000\r", "", -1 },
    { "T04\r", "ACK", -1 },
    { "TL\r", "ACK", -1 },
    { "T\r", "ACK", -1 },
    { "CT\r", "ACK", -1 },
    { nullptr, nullptr, 0 }
};

// megatec_testing[] without the I answer: the transport echoes "I\r" (TESTING branch)
static const QxTesting MEGATEC_NO_VENDOR[] = {
    { "Q1\r", "(215.0 195.0 230.0 014 49.0 22.7 30.0 00000000\r", -1 },
    { "F\r", "#230.0 000 024.0 50.0\r", -1 },
    { nullptr, nullptr, 0 }
};

#endif // QX_TESTING_TABLES_H
