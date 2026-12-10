#include <unity.h>
#include "EnumStageGap.h"

// Issue #36: pause of the USB Host library task between the enumeration stages

void setUp(void) {}
void tearDown(void) {}

void test_pause_between_enumeration_stages(void) {
    TEST_ASSERT_EQUAL_UINT32(20, enumStageGapMs());
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_pause_between_enumeration_stages);
    return UNITY_END();
}
