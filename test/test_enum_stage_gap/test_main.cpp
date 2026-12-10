#include <unity.h>
#include "EnumStageGap.h"

// Issue #36: pause of the USB Host library task between the enumeration stages.
// Issue #202: none once a UPS is claimed, where every control transfer of the driver passes
// through the same task.

void setUp(void) {}
void tearDown(void) {}

void test_pause_between_enumeration_stages(void) {
    TEST_ASSERT_EQUAL_UINT32(20, enumStageGapMs(false));
}

void test_no_pause_with_a_ups_claimed(void) {
    TEST_ASSERT_EQUAL_UINT32(0, enumStageGapMs(true));
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_pause_between_enumeration_stages);
    RUN_TEST(test_no_pause_with_a_ups_claimed);
    return UNITY_END();
}
