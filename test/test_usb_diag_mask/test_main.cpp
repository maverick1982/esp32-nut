#include <Arduino.h>
#include <unity.h>
#include <ArduinoJson.h>
#include <cstring>
#include <string>
#include <vector>
#include "ChunkWriter.h"
#include "UsbDiagJson.h"
#include "UsbDiagMask.h"
#include "UsbDiagSnapshot.h"

// US-181: the UPS serial number is masked in the snapshot of the USB diagnostics export.
// Every serial number of this file is invented.

void setUp(void) {}
void tearDown(void) {}

static std::string writeJson(const UsbDiagSnapshot& s) {
    std::string out;
    std::vector<char> buf(64);
    ChunkWriter w(buf.data(), buf.size(), [&out](const char* data, size_t n) { out.append(data, n); });
    UsbDiagJson::write(s, w);
    w.flush();
    return out;
}

static std::vector<uint8_t> bytes(const std::string& text) {
    return std::vector<uint8_t>(text.begin(), text.end());
}

static std::string text(const std::vector<uint8_t>& data) {
    return std::string(data.begin(), data.end());
}

static UsbDiagQxExchange exchange(const char* cmd, const std::string& answer) {
    UsbDiagQxExchange e;
    e.command = cmd;
    e.answer = bytes(answer);
    e.length = (int32_t)answer.size();
    return e;
}

static UsbDiagSnapshot hidSnapshot(const char* serial) {
    UsbDiagSnapshot s;
    s.firmware_version = "us181-test";
    s.vid = "463";
    s.pid = "ffff";
    s.manufacturer = "EATON";
    s.product = "Ellipse PRO";
    s.serial_number = serial;
    s.descriptor_hex = "05840904a101";
    s.driver = "EatonDriver";
    s.reports.push_back({1, 3, {1, 2, 255}});
    s.ups_data.push_back({"ups.model", "Ellipse PRO"});
    s.ups_data.push_back({"ups.serial", serial});
    s.ups_data.push_back({"ups.status", "OL"});
    return s;
}

static UsbDiagSnapshot qxSnapshot(const char* serial) {
    UsbDiagSnapshot s = hidSnapshot(serial);
    s.qx.present = true;
    return s;
}

// --- Fields that hold the serial number ---

void test_named_fields_are_masked(void) {
    UsbDiagSnapshot s = hidSnapshot("G123A45678");
    s.ups_data.push_back({"device.serial", "G123A45678"});
    s.ups_data.push_back({"unmapped.ups.powersummary.serialnumber", "ZZ-98 71"});
    maskSerialNumbers(s);
    TEST_ASSERT_EQUAL_STRING("XXXXXXXXXX", s.serial_number.c_str());
    TEST_ASSERT_EQUAL_STRING("XXXXXXXXXX", s.ups_data[1].value.c_str());
    TEST_ASSERT_EQUAL_STRING("XXXXXXXXXX", s.ups_data[3].value.c_str());
    TEST_ASSERT_EQUAL_STRING("XXXXXXXX", s.ups_data[4].value.c_str());
}

void test_usb_serial_adapter_is_masked(void) {
    UsbDiagSnapshot s = hidSnapshot("");
    s.serial.present = true;
    s.serial.serial_number = "AB12CD34";
    maskSerialNumbers(s);
    TEST_ASSERT_EQUAL_STRING("XXXXXXXX", s.serial.serial_number.c_str());
}

void test_other_fields_are_kept(void) {
    UsbDiagSnapshot s = hidSnapshot("G123A45678");
    s.ups_data.push_back({"serial.port", "auto"}); // "serial" is not in the last element
    maskSerialNumbers(s);
    TEST_ASSERT_EQUAL_STRING("EATON", s.manufacturer.c_str());
    TEST_ASSERT_EQUAL_STRING("Ellipse PRO", s.product.c_str());
    TEST_ASSERT_EQUAL_STRING("Ellipse PRO", s.ups_data[0].value.c_str());
    TEST_ASSERT_EQUAL_STRING("OL", s.ups_data[2].value.c_str());
    TEST_ASSERT_EQUAL_STRING("auto", s.ups_data[3].value.c_str());
}

// They tell how the UPS behaves (US-087, US-097), so the file is byte for byte the same
void test_meaningless_serials_are_kept(void) {
    for (const char* serial : {"", "    ", "000000000", "--------", " 0 "}) {
        UsbDiagSnapshot s = qxSnapshot(serial);
        s.qx.exchanges.push_back(exchange("Q1\r", "(230.0 000.0 230.0 000 50.0 27.4 00.0 00000000\r"));
        const std::string before = writeJson(s);
        maskSerialNumbers(s);
        TEST_ASSERT_EQUAL_STRING(before.c_str(), writeJson(s).c_str());
    }
}

void test_short_serial_is_masked_in_its_fields(void) {
    UsbDiagSnapshot s = hidSnapshot("A1");
    maskSerialNumbers(s);
    TEST_ASSERT_EQUAL_STRING("XX", s.serial_number.c_str());
    TEST_ASSERT_EQUAL_STRING("XX", s.ups_data[1].value.c_str());
}

// --- Raw data ---

void test_megatec_answer(void) {
    // I\r of Megatec: ups.serial is in the characters 8-15 (QxMegatec.cpp)
    UsbDiagSnapshot s = qxSnapshot("AB12CD34");
    s.qx.exchanges.push_back(exchange("I\r", "#MAKER  AB12CD34 MODEL 1234 VER 1.0   \r"));
    maskSerialNumbers(s);
    TEST_ASSERT_EQUAL_STRING("#MAKER  XXXXXXXX MODEL 1234 VER 1.0   \r", text(s.qx.exchanges[0].answer).c_str());
    TEST_ASSERT_EQUAL(39, s.qx.exchanges[0].length);
}

void test_padded_serial_is_found_without_its_spaces(void) {
    UsbDiagSnapshot s = qxSnapshot("AB12CD  ");
    s.qx.exchanges.push_back(exchange("I\r", "#MAKER  AB12CD\r"));
    maskSerialNumbers(s);
    TEST_ASSERT_EQUAL_STRING("#MAKER  XXXXXX\r", text(s.qx.exchanges[0].answer).c_str());
}

void test_qid_answer_without_the_variable(void) {
    UsbDiagSnapshot s = qxSnapshot("");
    s.qx.exchanges.push_back(exchange("QID\r", "(12345679012345\r"));
    s.qx.exchanges.push_back(exchange("QID\r", "(1234"));                // cut answer
    s.qx.exchanges.push_back(exchange("QID\r", std::string("(77\r\0\0", 6))); // padding kept
    maskSerialNumbers(s);
    TEST_ASSERT_EQUAL_STRING("(XXXXXXXXXXXXXX\r", text(s.qx.exchanges[0].answer).c_str());
    TEST_ASSERT_EQUAL_STRING("(XXXX", text(s.qx.exchanges[1].answer).c_str());
    TEST_ASSERT_TRUE(bytes(std::string("(XX\r\0\0", 6)) == s.qx.exchanges[2].answer);
}

void test_qid_answers_without_a_serial_are_kept(void) {
    for (const char* answer : {"(NAK\r", "NAK\r", "(ACK\r", "QID\r", "(00000000000000\r", "(\r", ""}) {
        UsbDiagSnapshot s = qxSnapshot("");
        s.qx.exchanges.push_back(exchange("QID\r", answer));
        maskSerialNumbers(s);
        TEST_ASSERT_EQUAL_STRING(answer, text(s.qx.exchanges[0].answer).c_str());
    }
}

// Answers out of step with the commands: the serial read by QID is masked everywhere
void test_qid_serial_in_another_exchange(void) {
    UsbDiagSnapshot s = qxSnapshot("");
    s.qx.exchanges.push_back(exchange("QVFW\r", "(12345679012345\r"));
    s.qx.exchanges.push_back(exchange("QID\r", "(12345679012345\r"));
    maskSerialNumbers(s);
    TEST_ASSERT_EQUAL_STRING("(XXXXXXXXXXXXXX\r", text(s.qx.exchanges[0].answer).c_str());
}

// A serial that contains another one is masked whole
void test_longer_serial_first(void) {
    UsbDiagSnapshot s = qxSnapshot("AB12CD");
    s.ups_data.push_back({"device.serial", "AB12CD3456"});
    s.qx.exchanges.push_back(exchange("I\r", "#AB12CD3456 AB12CD\r"));
    maskSerialNumbers(s);
    TEST_ASSERT_EQUAL_STRING("#XXXXXXXXXX XXXXXX\r", text(s.qx.exchanges[0].answer).c_str());
}

void test_utf16_string_answer(void) {
    UsbDiagSnapshot s = qxSnapshot("AB12CD34");
    s.qx.string_failure = true;
    s.qx.sf_answer_asked = true;
    std::vector<uint8_t> expected = {18, 3};
    s.qx.sf_answer = expected;
    for (char c : std::string("AB12CD34")) {
        s.qx.sf_answer.push_back((uint8_t)c);
        s.qx.sf_answer.push_back(0);
        expected.push_back('X');
        expected.push_back(0);
    }
    maskSerialNumbers(s);
    TEST_ASSERT_TRUE(expected == s.qx.sf_answer);
}

void test_report_data(void) {
    UsbDiagSnapshot s = hidSnapshot("AB12CD34");
    s.reports.push_back({9, 3, bytes("\x09" "AB12CD34" "\x01")});
    maskSerialNumbers(s);
    TEST_ASSERT_EQUAL_STRING("\x09" "XXXXXXXX" "\x01", text(s.reports[1].data).c_str());
    TEST_ASSERT_TRUE((std::vector<uint8_t>{1, 2, 255}) == s.reports[0].data);
}

// Too short or too uniform to be told from other data
void test_ambiguous_serial_is_not_searched(void) {
    for (const char* serial : {"A12B3", "000001", "110011"}) {
        UsbDiagSnapshot s = qxSnapshot(serial);
        const std::string answer = std::string("(00000000000001100110") + serial + "\r";
        s.qx.exchanges.push_back(exchange("QPIWS\r", answer));
        maskSerialNumbers(s);
        TEST_ASSERT_EQUAL_STRING(answer.c_str(), text(s.qx.exchanges[0].answer).c_str());
    }
}

void test_serial_inside_other_texts(void) {
    UsbDiagSnapshot s = hidSnapshot("AB12CD34");
    s.product = "UPS 650 SN:AB12CD34";
    s.ups_data.push_back({"ups.id", "AB12CD34/1"});
    maskSerialNumbers(s);
    TEST_ASSERT_EQUAL_STRING("UPS 650 SN:XXXXXXXX", s.product.c_str());
    TEST_ASSERT_EQUAL_STRING("XXXXXXXX/1", s.ups_data[3].value.c_str());
}

// --- The whole file ---

static std::string keysOf(JsonVariantConst v) {
    std::string out;
    if (v.is<JsonObjectConst>()) {
        for (JsonPairConst p : v.as<JsonObjectConst>()) out += std::string(p.key().c_str()) + "{" + keysOf(p.value()) + "}";
    } else if (v.is<JsonArrayConst>()) {
        for (JsonVariantConst e : v.as<JsonArrayConst>()) out += "[" + keysOf(e) + "]";
    }
    return out;
}

void test_exported_file_has_no_serial(void) {
    UsbDiagSnapshot s = qxSnapshot("AB12CD34");
    s.qx.exchanges.push_back(exchange("QID\r", "(AB12CD34\r"));
    s.reports.push_back({9, 3, bytes("AB12CD34")});
    const std::string before = writeJson(s);
    const char* hex = "41 42 31 32 43 44 33 34";
    const char* dec = "65, 66, 49, 50, 67, 68, 51, 52";
    TEST_ASSERT_TRUE(before.find(hex) != std::string::npos);
    TEST_ASSERT_TRUE(before.find(dec) != std::string::npos);

    maskSerialNumbers(s);
    const std::string after = writeJson(s);
    TEST_ASSERT_TRUE(after.find("AB12CD34") == std::string::npos);
    TEST_ASSERT_TRUE(after.find(hex) == std::string::npos);
    TEST_ASSERT_TRUE(after.find(dec) == std::string::npos);

    JsonDocument a, b;
    TEST_ASSERT_FALSE(deserializeJson(a, before));
    TEST_ASSERT_FALSE(deserializeJson(b, after));
    TEST_ASSERT_EQUAL_STRING(keysOf(a).c_str(), keysOf(b).c_str());
    TEST_ASSERT_EQUAL_STRING("(XXXXXXXX\r", b["qx"]["exchanges"][0]["answer_text"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("28 58 58 58 58 58 58 58 58 0D", b["qx"]["exchanges"][0]["answer_hex"].as<const char*>());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_named_fields_are_masked);
    RUN_TEST(test_usb_serial_adapter_is_masked);
    RUN_TEST(test_other_fields_are_kept);
    RUN_TEST(test_meaningless_serials_are_kept);
    RUN_TEST(test_short_serial_is_masked_in_its_fields);
    RUN_TEST(test_megatec_answer);
    RUN_TEST(test_padded_serial_is_found_without_its_spaces);
    RUN_TEST(test_qid_answer_without_the_variable);
    RUN_TEST(test_qid_answers_without_a_serial_are_kept);
    RUN_TEST(test_qid_serial_in_another_exchange);
    RUN_TEST(test_longer_serial_first);
    RUN_TEST(test_utf16_string_answer);
    RUN_TEST(test_report_data);
    RUN_TEST(test_ambiguous_serial_is_not_searched);
    RUN_TEST(test_serial_inside_other_texts);
    RUN_TEST(test_exported_file_has_no_serial);
    return UNITY_END();
}
