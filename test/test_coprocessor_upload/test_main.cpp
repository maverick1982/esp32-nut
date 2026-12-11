#include <unity.h>
#include <string.h>
#include <vector>
#include "CoprocessorUploadSession.h"

// ADR 0016 section 5: the upload of a Wi-Fi coprocessor firmware from the board page. The
// session checks the first 256 bytes (CoprocessorImage) before anything is written, then
// passes the file to the coprocessor; the route only translates HTTP. These cases keep the
// behaviour the upload had inside WebConfigServer (PR #167)

void setUp(void) {}
void tearDown(void) {}

// The writer of the coprocessor: records what it gets, fails on request
struct FakeWriter : ICoprocessorWriter {
    int begins = 0;
    int ends = 0;
    std::vector<uint8_t> bytes;
    bool fail_begin = false;
    bool fail_write = false;
    bool fail_end = false;
    bool begin() override {
        begins++;
        return !fail_begin;
    }
    bool write(const uint8_t* data, size_t len) override {
        if (fail_write) return false;
        bytes.insert(bytes.end(), data, data + len);
        return true;
    }
    bool end() override {
        ends++;
        return !fail_end;
    }
};

// First 256 bytes of esp32c6-v2.12.13.bin (as in test_coprocessor_image), then a body
static std::vector<uint8_t> image(size_t body_len = 1000) {
    std::vector<uint8_t> f(256, 0);
    f[0] = 0xE9;
    f[12] = 0x0D;
    f[32] = 0x32; f[33] = 0x54; f[34] = 0xCD; f[35] = 0xAB;
    memcpy(&f[48], "2.12.13", 7);
    memcpy(&f[80], "network_adapter", 15);
    memcpy(&f[144], "v5.5.5", 6);
    for (size_t i = 0; i < body_len; i++) f.push_back((uint8_t)(i * 7));
    return f;
}

void test_valid_image_in_one_chunk(void) {
    FakeWriter w;
    CoprocessorUploadSession s(w);
    const std::vector<uint8_t> f = image();
    s.start(true, "esp32c6");
    s.write(f.data(), f.size());
    s.finish();
    TEST_ASSERT_EQUAL_INT(1, w.begins);
    TEST_ASSERT_EQUAL_INT(1, w.ends);
    TEST_ASSERT_TRUE(w.bytes == f);
    TEST_ASSERT_EQUAL_UINT32(f.size(), s.written());
    TEST_ASSERT_EQUAL_STRING("2.12.13", s.version());
    const CoprocessorUploadSession::Response r = s.close();
    TEST_ASSERT_EQUAL_INT(200, r.status);
    TEST_ASSERT_EQUAL_STRING("2.12.13", r.version);
}

// The 256 bytes of the check may come in more than one chunk: checked once, written in order
void test_header_split_over_chunks(void) {
    FakeWriter w;
    CoprocessorUploadSession s(w);
    const std::vector<uint8_t> f = image();
    s.start(true, "esp32c6");
    s.write(f.data(), 100);
    TEST_ASSERT_EQUAL_INT(0, w.begins);
    s.write(f.data() + 100, 100);
    TEST_ASSERT_EQUAL_INT(0, w.begins);
    s.write(f.data() + 200, f.size() - 200);
    s.finish();
    TEST_ASSERT_EQUAL_INT(1, w.begins);
    TEST_ASSERT_TRUE(w.bytes == f);
    TEST_ASSERT_EQUAL_INT(200, s.close().status);
}

// A file shorter than the header is checked at the end, and refused
void test_short_file_checked_at_the_end(void) {
    FakeWriter w;
    CoprocessorUploadSession s(w);
    const std::vector<uint8_t> f = image(0);
    s.start(true, "esp32c6");
    s.write(f.data(), 200);
    s.finish();
    TEST_ASSERT_EQUAL_INT(0, w.begins);
    const CoprocessorUploadSession::Response r = s.close();
    TEST_ASSERT_EQUAL_INT(400, r.status);
    TEST_ASSERT_EQUAL_STRING("The file is too short to be a firmware image", r.error);
}

// A refused image: nothing reaches the coprocessor, the rest of the file is dropped
void test_refused_image_is_never_written(void) {
    FakeWriter w;
    CoprocessorUploadSession s(w);
    std::vector<uint8_t> f = image();
    memcpy(&f[80], "other_app\0\0\0\0\0\0", 15);
    s.start(true, "esp32c6");
    s.write(f.data(), 256);
    s.write(f.data() + 256, f.size() - 256);
    s.finish();
    TEST_ASSERT_EQUAL_INT(0, w.begins);
    TEST_ASSERT_EQUAL_INT(0, w.ends);
    TEST_ASSERT_TRUE(w.bytes.empty());
    TEST_ASSERT_TRUE(s.failed());
    const CoprocessorUploadSession::Response r = s.close();
    TEST_ASSERT_EQUAL_INT(400, r.status);
    TEST_ASSERT_EQUAL_STRING("Not an ESP-Hosted coprocessor firmware (project \"other_app\")", r.error);
}

void test_image_for_another_chip(void) {
    FakeWriter w;
    CoprocessorUploadSession s(w);
    std::vector<uint8_t> f = image();
    f[12] = 0x05;
    s.start(true, "esp32c6");
    s.write(f.data(), f.size());
    s.finish();
    const CoprocessorUploadSession::Response r = s.close();
    TEST_ASSERT_EQUAL_INT(400, r.status);
    TEST_ASSERT_EQUAL_STRING("The image is for another chip (chip ID 0x0005), the coprocessor is an esp32c6", r.error);
}

void test_not_authenticated(void) {
    FakeWriter w;
    CoprocessorUploadSession s(w);
    const std::vector<uint8_t> f = image();
    s.start(false, "esp32c6");
    s.write(f.data(), f.size());
    s.finish();
    TEST_ASSERT_EQUAL_INT(0, w.begins);
    const CoprocessorUploadSession::Response r = s.close();
    TEST_ASSERT_EQUAL_INT(401, r.status);
    TEST_ASSERT_EQUAL_STRING("Not authenticated", r.error);
}

void test_begin_refused(void) {
    FakeWriter w;
    w.fail_begin = true;
    CoprocessorUploadSession s(w);
    const std::vector<uint8_t> f = image();
    s.start(true, "esp32c6");
    s.write(f.data(), f.size());
    s.finish();
    TEST_ASSERT_TRUE(w.bytes.empty());
    TEST_ASSERT_EQUAL_INT(0, w.ends);
    const CoprocessorUploadSession::Response r = s.close();
    TEST_ASSERT_EQUAL_INT(500, r.status);
    TEST_ASSERT_EQUAL_STRING("The coprocessor did not start the update: its old firmware stays", r.error);
}

void test_write_refused(void) {
    FakeWriter w;
    w.fail_write = true;
    CoprocessorUploadSession s(w);
    const std::vector<uint8_t> f = image();
    s.start(true, "esp32c6");
    s.write(f.data(), f.size());
    s.finish();
    TEST_ASSERT_EQUAL_INT(0, w.ends);
    const CoprocessorUploadSession::Response r = s.close();
    TEST_ASSERT_EQUAL_INT(500, r.status);
    TEST_ASSERT_EQUAL_STRING("The coprocessor did not accept the data: its old firmware stays", r.error);
}

void test_end_refused(void) {
    FakeWriter w;
    w.fail_end = true;
    CoprocessorUploadSession s(w);
    const std::vector<uint8_t> f = image();
    s.start(true, "esp32c6");
    s.write(f.data(), f.size());
    s.finish();
    const CoprocessorUploadSession::Response r = s.close();
    TEST_ASSERT_EQUAL_INT(500, r.status);
    TEST_ASSERT_EQUAL_STRING("The coprocessor refused the image: its old firmware stays", r.error);
}

// An interrupted upload never ends the update: the coprocessor keeps its old firmware
void test_aborted_upload(void) {
    FakeWriter w;
    CoprocessorUploadSession s(w);
    const std::vector<uint8_t> f = image();
    s.start(true, "esp32c6");
    s.write(f.data(), 600);
    s.abort();
    TEST_ASSERT_EQUAL_INT(1, w.begins);
    TEST_ASSERT_EQUAL_INT(0, w.ends);
    TEST_ASSERT_EQUAL_UINT32(600, s.written());
    TEST_ASSERT_FALSE(s.started());
    const CoprocessorUploadSession::Response r = s.close();
    TEST_ASSERT_EQUAL_INT(400, r.status);
    TEST_ASSERT_EQUAL_STRING("multipart upload required", r.error);
}

void test_no_file_received(void) {
    FakeWriter w;
    CoprocessorUploadSession s(w);
    s.start(true, "esp32c6");
    s.finish();
    // The empty file is checked at the end and refused as too short, as before
    const CoprocessorUploadSession::Response r = s.close();
    TEST_ASSERT_EQUAL_INT(400, r.status);
    TEST_ASSERT_EQUAL_STRING("The file is too short to be a firmware image", r.error);
}

// A POST that is not a multipart upload never started a session
void test_no_upload(void) {
    FakeWriter w;
    CoprocessorUploadSession s(w);
    const CoprocessorUploadSession::Response r = s.close();
    TEST_ASSERT_EQUAL_INT(400, r.status);
    TEST_ASSERT_EQUAL_STRING("multipart upload required", r.error);
}

// close() ends the session; a new upload starts clean
void test_new_upload_after_a_refused_one(void) {
    FakeWriter w;
    CoprocessorUploadSession s(w);
    s.start(false, "esp32c6");
    s.finish();
    TEST_ASSERT_EQUAL_INT(401, s.close().status);
    const std::vector<uint8_t> f = image();
    s.start(true, "esp32c6");
    s.write(f.data(), f.size());
    s.finish();
    TEST_ASSERT_EQUAL_INT(200, s.close().status);
    TEST_ASSERT_EQUAL_UINT32(f.size(), s.written());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_valid_image_in_one_chunk);
    RUN_TEST(test_header_split_over_chunks);
    RUN_TEST(test_short_file_checked_at_the_end);
    RUN_TEST(test_refused_image_is_never_written);
    RUN_TEST(test_image_for_another_chip);
    RUN_TEST(test_not_authenticated);
    RUN_TEST(test_begin_refused);
    RUN_TEST(test_write_refused);
    RUN_TEST(test_end_refused);
    RUN_TEST(test_aborted_upload);
    RUN_TEST(test_no_file_received);
    RUN_TEST(test_no_upload);
    RUN_TEST(test_new_upload_after_a_refused_one);
    return UNITY_END();
}
