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

// "sair" por toque longo no canto (firmwares que redesenham a tela inteira)
void test_hold_fires_after_hold_time() {
    ExitHold h;
    TEST_ASSERT_FALSE(exit_hold_update(h, true, 300, 230, 0));
    TEST_ASSERT_FALSE(exit_hold_update(h, true, 300, 230, 999));
    TEST_ASSERT_TRUE(exit_hold_update(h, true, 300, 230, 1000));
}
void test_hold_fires_once() {
    ExitHold h;
    exit_hold_update(h, true, 300, 230, 0);
    TEST_ASSERT_TRUE(exit_hold_update(h, true, 300, 230, 1200));
    TEST_ASSERT_FALSE(exit_hold_update(h, true, 300, 230, 2500));
}
void test_hold_lift_resets() {
    ExitHold h;
    exit_hold_update(h, true, 300, 230, 0);
    exit_hold_update(h, false, 0, 0, 500);
    exit_hold_update(h, true, 300, 230, 600);
    TEST_ASSERT_FALSE(exit_hold_update(h, true, 300, 230, 1500));
    TEST_ASSERT_TRUE(exit_hold_update(h, true, 300, 230, 1600));
}
void test_hold_outside_corner_resets() {
    ExitHold h;
    exit_hold_update(h, true, 300, 230, 0);
    TEST_ASSERT_FALSE(exit_hold_update(h, true, 100, 100, 800));
    TEST_ASSERT_FALSE(exit_hold_update(h, true, 300, 230, 900));
    TEST_ASSERT_FALSE(exit_hold_update(h, true, 300, 230, 1800));
    TEST_ASSERT_TRUE(exit_hold_update(h, true, 300, 230, 1900));
}
void test_hold_millis_wraparound() {
    ExitHold h;
    exit_hold_update(h, true, 300, 230, 0xFFFFFE00u);
    TEST_ASSERT_TRUE(exit_hold_update(h, true, 300, 230, 0x00000200u));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_exit_hit_center);
    RUN_TEST(test_exit_hit_padding);
    RUN_TEST(test_exit_hit_corner_extreme);
    RUN_TEST(test_exit_miss_far);
    RUN_TEST(test_boot_entry);
    RUN_TEST(test_hold_fires_after_hold_time);
    RUN_TEST(test_hold_fires_once);
    RUN_TEST(test_hold_lift_resets);
    RUN_TEST(test_hold_outside_corner_resets);
    RUN_TEST(test_hold_millis_wraparound);
    return UNITY_END();
}
