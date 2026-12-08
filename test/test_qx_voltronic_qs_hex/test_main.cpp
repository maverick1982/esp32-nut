#include <unity.h>
#include <stdio.h>
#include <string.h>
#include "QxEngine.h"
#include "QxProtocols.h"
#include "QxTestingTransport.h"
#include "QxTestingTables.h"

// #169: the Voltronic-QS-Hex protocol (nut_repo/drivers/nutdrv_qx_voltronic-qs-hex.c) replayed
// with its upstream testing table (VOLTRONIC_QS_HEX_TESTING, test/mocks/QxTestingTables.h) in
// the order of nutdrv_qx: claim -> initups -> initinfo -> updateinfo, then instcmd/setvar.
// Expected values follow the value functions of upstream on the decoded QS answer.

void setUp(void) {}
void tearDown(void) {}

struct Run {
    QxTestingTransport t;
    QxEngine e;
    UPSData d;
    explicit Run(const QxTesting* table = VOLTRONIC_QS_HEX_TESTING)
        : t(table, QX_VOLTRONIC_QS_HEX.rejected), e(QX_VOLTRONIC_QS_HEX, t) {}
    // claim -> initups -> initinfo (t = 0 ms) -> first updateinfo (t = 2 000 ms, quick)
    bool start() {
        if (!e.claim(d)) return false;
        e.initUps();
        if (!e.initInfo(d, 0)) return false;
        return e.updateInfo(d, 2000) == QxEngine::Update::Ok;
    }
    const char* get(const char* key) {
        const String* v = d.find(key);
        return v ? v->c_str() : "(missing)";
    }
    String status() const { return UPSData::computeUPSStatusString(d); }
    const char* last() const { return t.sent.empty() ? "" : t.sent.back().c_str(); }
    bool skipped(const char* name, uint32_t flag = 0) const {
        return (e.flags(e.findNutInfo(name, flag, 0)) & QX_FLAG_SKIP) != 0;
    }
};

// A 'T' protocol unit: the QS answer of the comment of voltronic_qs_hex_qx2nut[] with an
// eleventh token (ratings bits 00000010) and output voltage 0x6803 (220.26 V, no rounding tie).
// It decodes to "#6901 6c 6803 6c 00 5fd7 12c000 e4 1e 00001001 00000010": the 0x00 bytes stay
static const QxTesting T_TESTING[] = {
    { "QS\r", "#\x69\x01 \x6C \x68\x03 \x6C \x00 \x5F\xD7 \x12\xC0\x00 \xE4 \x1E \x09 \x02\r", 28 },
    { "M\r", "T\r", -1 },
    { "T\r", "", -1 },
    { nullptr, nullptr, 0 }
};

// The INNO TECH 0665:5161 of #169 (NUT 2.8.1: Voltronic-QS-Hex, ups.firmware.aux PM-P): a QS
// answer of its USB Diagnostics export, with the five NUL bytes the cypress bridge adds after CR
static const QxTesting INNO_TECH_TESTING[] = {
    { "QS\r", "#\x6F\x02 \x6C \x6F\x02 \x6C \x18 \x5F\xDA \x28\x02\x12\xD0 \xE2 \x1E \x08\r\0\0\0\0\0", 32 },
    { "M\r", "P\r", -1 },
    { nullptr, nullptr, 0 }
};

// --- Claim -------------------------------------------------------------------------------

void test_claim_sends_m_then_qs(void) {
    Run r;
    TEST_ASSERT_TRUE(r.e.claim(r.d));
    TEST_ASSERT_EQUAL_UINT(2, r.t.sent.size());
    TEST_ASSERT_EQUAL_STRING("M\r", r.t.sent[0].c_str());
    TEST_ASSERT_EQUAL_STRING("QS\r", r.t.sent[1].c_str());
    TEST_ASSERT_EQUAL_STRING("PM-P", r.get("ups.firmware.aux"));
    TEST_ASSERT_EQUAL_STRING("112.2", r.get("input.voltage"));
}

// "We need at least M and QS": no reply to M ends the claim before QS
void test_claim_stops_when_m_fails(void) {
    Run r;
    r.t.failNext(1);
    TEST_ASSERT_FALSE(r.e.claim(r.d));
    TEST_ASSERT_EQUAL_UINT(1, r.t.sent.size());
}

// voltronic_qs_hex_protocol(): only P and T (case-insensitive) are protocols
void test_claim_rejects_other_protocols(void) {
    Run r;
    r.t.override("M\r", "X\r");
    TEST_ASSERT_FALSE(r.e.claim(r.d));
    TEST_ASSERT_EQUAL_UINT(1, r.t.sent.size());
    Run lower;
    lower.t.override("M\r", "p\r");
    TEST_ASSERT_TRUE(lower.e.claim(lower.d));
    TEST_ASSERT_EQUAL_STRING("PM-p", lower.get("ups.firmware.aux"));
}

// A QS failure after M removes ups.firmware.aux again
void test_claim_without_qs_removes_the_protocol(void) {
    Run r;
    r.t.override("QS\r", "#\x6C\x01 \x35\r"); // 2 tokens: noncompliant
    TEST_ASSERT_FALSE(r.e.claim(r.d));
    TEST_ASSERT_EQUAL_UINT(2, r.t.sent.size());
    TEST_ASSERT_NULL(r.d.find("ups.firmware.aux"));
}

// A unit that echoes the commands it does not know (megatec) is not claimed
void test_claim_ignores_an_echo(void) {
    Run r;
    r.t.override("M\r", "M\r");
    TEST_ASSERT_FALSE(r.e.claim(r.d));
    TEST_ASSERT_EQUAL_UINT(1, r.t.sent.size());
}

// --- Values of the testing table ('P' protocol) ------------------------------------------

void test_testing_values(void) {
    Run r;
    TEST_ASSERT_TRUE(r.start());
    TEST_ASSERT_EQUAL_STRING("Voltronic-QS-Hex 0.12", r.get("driver.version.data"));
    TEST_ASSERT_EQUAL_STRING("PM-P", r.get("ups.firmware.aux"));
    // #6c01 35 6c01 35 03 519a 1312d0 e6 1e 00001001
    // 0123456789012345678901234567890123456789012345
    TEST_ASSERT_EQUAL_STRING("112.2", r.get("input.voltage"));   // 0x6c01 * 0x35 / 51 (integer) / 256
    TEST_ASSERT_EQUAL_STRING("112.2", r.get("output.voltage"));
    TEST_ASSERT_EQUAL_STRING("3", r.get("ups.load"));            // %ld
    TEST_ASSERT_EQUAL_STRING("59.8", r.get("output.frequency")); // 0x1312d0 / 0x519a
    TEST_ASSERT_EQUAL_STRING("13.53", r.get("battery.voltage")); // 0xe6 * 0x1e / 510
    TEST_ASSERT_EQUAL_STRING("offline / line interactive", r.get("ups.type")); // 42 '1'
    TEST_ASSERT_EQUAL_STRING("enabled", r.get("ups.beeper.status"));           // 45 '1'
    TEST_ASSERT_EQUAL_STRING("OL", r.status().c_str());
    TEST_ASSERT_NULL(r.d.find("ups.alarm"));
    // The settable delays of the table: DEFAULT_ONDELAY / DEFAULT_OFFDELAY
    TEST_ASSERT_EQUAL_STRING("180", r.get("ups.delay.start"));
    TEST_ASSERT_EQUAL_STRING("30", r.get("ups.delay.shutdown"));
    // 'P': the ratings bits and the battery test stay skipped
    TEST_ASSERT_NULL(r.d.find("output.frequency.nominal"));
    TEST_ASSERT_NULL(r.d.find("battery.voltage.nominal"));
    TEST_ASSERT_NULL(r.d.find("output.voltage.nominal"));
    TEST_ASSERT_TRUE(r.skipped("test.battery.start.quick", QX_FLAG_CMD));
    TEST_ASSERT_FALSE(r.e.commandOffered("test.battery.start.quick"));
}

// --- 'T' protocol -------------------------------------------------------------------------

void test_t_protocol_ratings_bits(void) {
    Run r(T_TESTING);
    TEST_ASSERT_TRUE(r.start());
    TEST_ASSERT_EQUAL_STRING("PM-T", r.get("ups.firmware.aux"));
    // #6901 6c 6803 6c 00 5fd7 12c000 e4 1e 00001001 00000010
    // 0123456789012345678901234567890123456789012345678901234
    TEST_ASSERT_EQUAL_STRING("222.4", r.get("input.voltage"));
    TEST_ASSERT_EQUAL_STRING("220.3", r.get("output.voltage"));
    TEST_ASSERT_EQUAL_STRING("0", r.get("ups.load"));
    TEST_ASSERT_EQUAL_STRING("50.1", r.get("output.frequency"));
    TEST_ASSERT_EQUAL_STRING("13.41", r.get("battery.voltage"));
    TEST_ASSERT_EQUAL_STRING("50.0", r.get("output.frequency.nominal")); // 47 '0'
    TEST_ASSERT_EQUAL_STRING("12.0", r.get("battery.voltage.nominal"));  // 48-49 "00"
    TEST_ASSERT_EQUAL_STRING("220.0", r.get("output.voltage.nominal"));  // 52-54 "010"
    TEST_ASSERT_TRUE(r.e.commandOffered("test.battery.start.quick"));
    TEST_ASSERT_TRUE(r.e.instcmd(r.d, "test.battery.start.quick", nullptr) == QxEngine::Instcmd::Handled);
    TEST_ASSERT_EQUAL_STRING("T\r", r.last());
}

// voltronic_qs_hex_process_ratings_bits(): every coded value, and the unknown output voltage
void test_t_protocol_ratings_codes(void) {
    struct Case {
        unsigned char bits;
        const char* freq;
        const char* batt;
        const char* volt;
    } cases[] = {
        // Bit 7 is position 47, bit 0 position 54. 0x10: reserved bit 50 set, ignored
        { 0x10, "50.0", "12.0", "110.0" }, { 0xE1, "60.0", "48.0", "120.0" },
        { 0x22, "50.0", "24.0", "220.0" }, { 0xC3, "60.0", "36.0", "230.0" },
        { 0x04, "50.0", "12.0", "240.0" }, { 0x05, "50.0", "12.0", "(missing)" },
    };
    for (const auto& c : cases) {
        char qs[32];
        snprintf(qs, sizeof(qs), "#\x69\x01 \x6C \x68\x03 \x6C \x01 \x5F\xD7 \x12\xC0\x01 \xE4 \x1E \x09 %c\r", c.bits);
        Run r(T_TESTING);
        r.t.override("QS\r", qs);
        TEST_ASSERT_TRUE(r.start());
        char msg[8];
        snprintf(msg, sizeof(msg), "0x%02X", c.bits);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(c.freq, r.get("output.frequency.nominal"), msg);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(c.batt, r.get("battery.voltage.nominal"), msg);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(c.volt, r.get("output.voltage.nominal"), msg);
    }
}

// A 'P' unit answers 10 tokens: the ratings rows (answer_len 56) are not unskipped
void test_t_answer_of_a_p_unit_has_no_ratings(void) {
    Run r(T_TESTING);
    r.t.override("M\r", "P\r");
    TEST_ASSERT_TRUE(r.start());
    TEST_ASSERT_NULL(r.d.find("output.voltage.nominal"));
    TEST_ASSERT_TRUE(r.skipped("output.voltage.nominal"));
}

// --- The unit of #169 --------------------------------------------------------------------

void test_inno_tech_export_values(void) {
    Run r(INNO_TECH_TESTING);
    TEST_ASSERT_TRUE(r.start());
    TEST_ASSERT_EQUAL_STRING("PM-P", r.get("ups.firmware.aux"));
    // #6f02 6c 6f02 6c 18 5fda 1312d0 e2 1e 00001000 (0x28 0x02 -> 13 in the frequency)
    TEST_ASSERT_EQUAL_STRING("235.1", r.get("input.voltage"));
    TEST_ASSERT_EQUAL_STRING("235.1", r.get("output.voltage"));
    TEST_ASSERT_EQUAL_STRING("24", r.get("ups.load"));
    TEST_ASSERT_EQUAL_STRING("50.9", r.get("output.frequency"));
    TEST_ASSERT_EQUAL_STRING("13.29", r.get("battery.voltage"));
    TEST_ASSERT_EQUAL_STRING("offline / line interactive", r.get("ups.type"));
    TEST_ASSERT_EQUAL_STRING("disabled", r.get("ups.beeper.status"));
    TEST_ASSERT_EQUAL_STRING("OL", r.status().c_str());
}

// --- Answer preprocess ---------------------------------------------------------------------

// voltronic_qs_hex_preprocess_qs_answer(): wrong leading character, wrong token count
void test_noncompliant_answers_fail_the_walk(void) {
    const char* bad[] = {
        "(\x6C\x01 \x35 \x6C\x01 \x35 \x03 \x51\x9A \x12\x12\xD0 \xE6 \x1E \x09\r",       // leading
        "#\x6C\x01 \x35 \x6C\x01 \x35 \x03 \x51\x9A \x12\x12\xD0 \xE6 \x09\r",            // 9 tokens
        "#\x6C\x01 \x35 \x6C\x01 \x35 \x03 \x51\x9A \x12\x12\xD0 \xE6 \x1E \x09 \x01 \x01\r", // 12
        "#\x6C\x01 \x35 \x6C\x01 \x35 \x03 \x51 \x12\x12\xD0 \xE6 \x1E \x09\r",           // short token
    };
    for (const char* qs : bad) {
        Run r;
        TEST_ASSERT_TRUE(r.start());
        r.t.override("QS\r", qs);
        TEST_ASSERT_TRUE_MESSAGE(r.e.updateInfo(r.d, 4000) != QxEngine::Update::Ok, qs);
    }
}

// 0x28 followed by a byte that is not an escape code is data
void test_unknown_escape_is_data(void) {
    Run r;
    r.t.override("QS\r", "#\x6C\x01 \x35 \x6C\x01 \x35 \x28 \x51\x9A \x28\x02\x12\xD0 \xE6 \x1E \x09\r");
    TEST_ASSERT_TRUE(r.start());
    TEST_ASSERT_EQUAL_STRING("40", r.get("ups.load")); // 0x28
}

// --- Instant commands and delays ------------------------------------------------------------

void test_instcmd_of_the_testing_table(void) {
    Run r;
    TEST_ASSERT_TRUE(r.start());
    struct Case {
        const char* name;
        const char* sent;
        QxEngine::Instcmd rc;
    } cases[] = {
        { "beeper.toggle", "Q\r", QxEngine::Instcmd::Handled },
        { "load.off", "S00R0000\r", QxEngine::Instcmd::Handled },
        { "load.on", "C\r", QxEngine::Instcmd::Handled },
        { "shutdown.stop", "C\r", QxEngine::Instcmd::Handled },
        // offdelay 30, ondelay 180: not in the table, the rejected "N\r" answers
        { "shutdown.return", "S.5R0003\r", QxEngine::Instcmd::Failed },
        // "N\r" in the table: rejected
        { "shutdown.stayoff", "S.5R0000\r", QxEngine::Instcmd::Failed },
    };
    for (const auto& c : cases) {
        TEST_ASSERT_TRUE_MESSAGE(r.e.commandOffered(c.name), c.name);
        QxEngine::Instcmd rc = r.e.instcmd(r.d, c.name, nullptr);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(c.sent, r.last(), c.name);
        TEST_ASSERT_TRUE_MESSAGE(rc == c.rc, c.name);
    }
    // offdelay 120, ondelay 300 -> S02R0005
    TEST_ASSERT_TRUE(r.e.setvar(r.d, "ups.delay.shutdown", "120") == QxEngine::Setvar::Handled);
    TEST_ASSERT_TRUE(r.e.setvar(r.d, "ups.delay.start", "300") == QxEngine::Setvar::Handled);
    TEST_ASSERT_TRUE(r.e.instcmd(r.d, "shutdown.return", nullptr) == QxEngine::Instcmd::Handled);
    TEST_ASSERT_EQUAL_STRING("S02R0005\r", r.last());
}

// voltronic_qs_hex_r_ondelay (60-599940) and voltronic_qs_hex_r_offdelay (12-540)
void test_delay_ranges(void) {
    Run r;
    TEST_ASSERT_TRUE(r.start());
    TEST_ASSERT_TRUE(r.e.setvar(r.d, "ups.delay.start", "0") == QxEngine::Setvar::Unknown);
    TEST_ASSERT_TRUE(r.e.setvar(r.d, "ups.delay.start", "60") == QxEngine::Setvar::Handled);
    TEST_ASSERT_TRUE(r.e.setvar(r.d, "ups.delay.start", "599940") == QxEngine::Setvar::Handled);
    TEST_ASSERT_TRUE(r.e.setvar(r.d, "ups.delay.start", "600000") == QxEngine::Setvar::Unknown);
    TEST_ASSERT_TRUE(r.e.setvar(r.d, "ups.delay.shutdown", "11") == QxEngine::Setvar::Unknown);
    TEST_ASSERT_TRUE(r.e.setvar(r.d, "ups.delay.shutdown", "540") == QxEngine::Setvar::Handled);
    TEST_ASSERT_TRUE(r.e.setvar(r.d, "ups.delay.shutdown", "600") == QxEngine::Setvar::Unknown);
}

#ifdef PIO_UNIT_TESTING
#ifndef ARDUINO
int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_claim_sends_m_then_qs);
    RUN_TEST(test_claim_stops_when_m_fails);
    RUN_TEST(test_claim_rejects_other_protocols);
    RUN_TEST(test_claim_without_qs_removes_the_protocol);
    RUN_TEST(test_claim_ignores_an_echo);
    RUN_TEST(test_testing_values);
    RUN_TEST(test_t_protocol_ratings_bits);
    RUN_TEST(test_t_protocol_ratings_codes);
    RUN_TEST(test_t_answer_of_a_p_unit_has_no_ratings);
    RUN_TEST(test_inno_tech_export_values);
    RUN_TEST(test_noncompliant_answers_fail_the_walk);
    RUN_TEST(test_unknown_escape_is_data);
    RUN_TEST(test_instcmd_of_the_testing_table);
    RUN_TEST(test_delay_ranges);
    return UNITY_END();
}
#endif
#endif
