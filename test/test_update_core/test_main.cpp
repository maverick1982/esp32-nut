#include <unity.h>
#include <string.h>
#include "FirmwareVersion.h"
#include "ReleaseInfo.h"

void setUp(void) {}
void tearDown(void) {}

// --- Versions ---

void test_version_parse(void) {
    FirmwareVersion v;
    TEST_ASSERT_TRUE(parseFirmwareVersion("v1.16.0", v));
    TEST_ASSERT_EQUAL_UINT32(1, v.major);
    TEST_ASSERT_EQUAL_UINT32(16, v.minor);
    TEST_ASSERT_EQUAL_UINT32(0, v.patch);
    TEST_ASSERT_FALSE(v.prerelease);
    TEST_ASSERT_TRUE(parseFirmwareVersion("v2.0.1-rc1", v));
    TEST_ASSERT_TRUE(v.prerelease);
    TEST_ASSERT_FALSE(parseFirmwareVersion("1.16.0", v));
    TEST_ASSERT_FALSE(parseFirmwareVersion("v1.16.0-beta", v));
    TEST_ASSERT_FALSE(parseFirmwareVersion("v1.16.0-rc", v));
    TEST_ASSERT_FALSE(parseFirmwareVersion("v1.16.0-rc1x", v));
    TEST_ASSERT_FALSE(parseFirmwareVersion("v1.16.0-3-gabc123", v));
    TEST_ASSERT_FALSE(parseFirmwareVersion("update-test", v));
    TEST_ASSERT_FALSE(parseFirmwareVersion("dev", v));
    TEST_ASSERT_FALSE(parseFirmwareVersion("v1.16", v));
    TEST_ASSERT_FALSE(parseFirmwareVersion("v1.16.0.1", v));
    TEST_ASSERT_FALSE(parseFirmwareVersion("feature-x", v));
    TEST_ASSERT_FALSE(parseFirmwareVersion("", v));
    TEST_ASSERT_FALSE(parseFirmwareVersion(nullptr, v));
}

void test_version_compare(void) {
    FirmwareVersion a, b;
    parseFirmwareVersion("v1.16.0", a);
    parseFirmwareVersion("v1.17.0", b);
    TEST_ASSERT_TRUE(compareFirmwareVersions(a, b) < 0);
    parseFirmwareVersion("v1.16.10", b);
    TEST_ASSERT_TRUE(compareFirmwareVersions(a, b) < 0);
    parseFirmwareVersion("v1.16.0-rc1", b);
    TEST_ASSERT_TRUE(compareFirmwareVersions(b, a) < 0);
    parseFirmwareVersion("v1.16.0", b);
    TEST_ASSERT_EQUAL(0, compareFirmwareVersions(a, b));
}

void test_release_build(void) {
    TEST_ASSERT_TRUE(isReleaseBuild("v1.18.0"));
    TEST_ASSERT_TRUE(isReleaseBuild("v1.18.0-rc1"));
    TEST_ASSERT_FALSE(isReleaseBuild("dev"));
    TEST_ASSERT_FALSE(isReleaseBuild(""));
    TEST_ASSERT_FALSE(isReleaseBuild(nullptr));
}

// --- Release file of this board ---

void test_release_asset_names(void) {
    TEST_ASSERT_EQUAL_STRING("esp32-nut-v1.16.0-ota.bin", releaseAssetName("v1.16.0", "").c_str());
    TEST_ASSERT_EQUAL_STRING("esp32-nut-v1.16.0-esp32-p4-eth-v1-ota.bin",
                             releaseAssetName("v1.16.0", "-esp32-p4-eth-v1").c_str());
    TEST_ASSERT_EQUAL_STRING("", releaseAssetName("v1.16.0", nullptr).c_str());
    TEST_ASSERT_EQUAL_STRING("", releaseAssetName("", "-esp32-p4-eth").c_str());
}

// The template the Web UI fills with the tag of the latest release
void test_release_asset_template(void) {
    TEST_ASSERT_EQUAL_STRING("esp32-nut-{tag}-esp32-s3-standard-ota.bin",
                             releaseAssetName("{tag}", "-esp32-s3-standard").c_str());
    TEST_ASSERT_EQUAL_STRING("esp32-nut-v1.19.0-esp32-s3-standard-ota.bin",
                             releaseAssetName("v1.19.0", "-esp32-s3-standard").c_str());
    TEST_ASSERT_EQUAL_STRING("", releaseAssetName("{tag}", nullptr).c_str());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_version_parse);
    RUN_TEST(test_version_compare);
    RUN_TEST(test_release_build);
    RUN_TEST(test_release_asset_names);
    RUN_TEST(test_release_asset_template);
    return UNITY_END();
}
