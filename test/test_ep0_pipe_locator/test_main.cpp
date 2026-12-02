#include <unity.h>
#include <string.h>
#include "Ep0PipeLocator.h"

// US-157: the EP0 default pipe is read from the private device_t of ESP-IDF 5.5 only
// after the endpoint handle proves the mirrored layout.

void setUp(void) {}
void tearDown(void) {}

static int fakeEp;
static int otherEp;
static int fakePipe;

static void makeDevice(Idf55DeviceLayout& dev, uint8_t storedAt) {
    memset(&dev, 0, sizeof(dev));
    dev.endpoints[ep0EndpointIndex(storedAt)] = &fakeEp;
    dev.default_pipe = &fakePipe;
}

void test_endpoint_index_matches_usbh(void) {
    TEST_ASSERT_EQUAL_INT(0, ep0EndpointIndex(0x01));
    TEST_ASSERT_EQUAL_INT(14, ep0EndpointIndex(0x0F));
    TEST_ASSERT_EQUAL_INT(15, ep0EndpointIndex(0x81));
    TEST_ASSERT_EQUAL_INT(29, ep0EndpointIndex(0x8F));
    TEST_ASSERT_EQUAL_INT(-1, ep0EndpointIndex(0x00));
    TEST_ASSERT_EQUAL_INT(-1, ep0EndpointIndex(0x80));
}

void test_locates_default_pipe(void) {
    Idf55DeviceLayout dev;
    makeDevice(dev, 0x81);
    TEST_ASSERT_EQUAL_PTR(&fakePipe, ep0LocateDefaultPipe(&dev, &fakeEp, 0x81));
}

void test_null_default_pipe_is_returned_as_null(void) {
    Idf55DeviceLayout dev;
    makeDevice(dev, 0x81);
    dev.default_pipe = nullptr;
    TEST_ASSERT_NULL(ep0LocateDefaultPipe(&dev, &fakeEp, 0x81));
}

void test_rejects_bad_arguments(void) {
    Idf55DeviceLayout dev;
    makeDevice(dev, 0x81);
    TEST_ASSERT_NULL(ep0LocateDefaultPipe(&dev, &otherEp, 0x81));
    TEST_ASSERT_NULL(ep0LocateDefaultPipe(&dev, nullptr, 0x81));
    TEST_ASSERT_NULL(ep0LocateDefaultPipe(nullptr, &fakeEp, 0x81));
    TEST_ASSERT_NULL(ep0LocateDefaultPipe(&dev, &fakeEp, 0x00));
}

void test_direction_matters(void) {
    Idf55DeviceLayout dev;
    makeDevice(dev, 0x01);
    TEST_ASSERT_NULL(ep0LocateDefaultPipe(&dev, &fakeEp, 0x81));
    TEST_ASSERT_EQUAL_PTR(&fakePipe, ep0LocateDefaultPipe(&dev, &fakeEp, 0x01));
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_endpoint_index_matches_usbh);
    RUN_TEST(test_locates_default_pipe);
    RUN_TEST(test_null_default_pipe_is_returned_as_null);
    RUN_TEST(test_rejects_bad_arguments);
    RUN_TEST(test_direction_matters);
    return UNITY_END();
}
