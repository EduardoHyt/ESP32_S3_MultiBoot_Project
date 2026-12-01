#include <unity.h>
#include "exit_logic.h"

void setUp() {}
void tearDown() {}

void test_exit_hit_center() { TEST_ASSERT_TRUE(exit_hit(294, 227)); }
void test_exit_hit_padding() {
    TEST_ASSERT_TRUE(exit_hit(267, 213));
    TEST_ASSERT_FALSE(exit_hit(265, 227));
}
void test_exit_hit_corner_extreme() { TEST_ASSERT_TRUE(exit_hit(319, 239)); }
void test_exit_miss_far() {
    TEST_ASSERT_FALSE(exit_hit(160, 120));
    TEST_ASSERT_FALSE(exit_hit(10, 230));
}
void test_boot_entry() {
    TEST_ASSERT_TRUE(boot_entry_for(true) == BootEntry::LauncherMenu);
    TEST_ASSERT_TRUE(boot_entry_for(false) == BootEntry::LockScreen);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_exit_hit_center);
    RUN_TEST(test_exit_hit_padding);
    RUN_TEST(test_exit_hit_corner_extreme);
    RUN_TEST(test_exit_miss_far);
    RUN_TEST(test_boot_entry);
    return UNITY_END();
}
