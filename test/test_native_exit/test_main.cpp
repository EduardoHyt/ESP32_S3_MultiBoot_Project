#include <unity.h>
#include "exit_logic.h"
#include "pinout_config.h"

void setUp() {}
void tearDown() {}

// Launcher em pe (240x320): botao em (192, 298), 44x18, margem 6
void test_exit_hit_center() { TEST_ASSERT_TRUE(exit_hit(214, 307)); }
void test_exit_hit_padding() {
    TEST_ASSERT_TRUE(exit_hit(186, 292));
    TEST_ASSERT_FALSE(exit_hit(184, 307));
    TEST_ASSERT_FALSE(exit_hit(214, 290));
}
void test_exit_hit_corner_extreme() { TEST_ASSERT_TRUE(exit_hit(239, 319)); }
void test_exit_miss_far() {
    TEST_ASSERT_FALSE(exit_hit(120, 160));
    TEST_ASSERT_FALSE(exit_hit(10, 310));
}

// "sair" por toque longo no canto (firmwares que redesenham a tela inteira)
void test_hold_fires_after_hold_time() {
    ExitHold h;
    TEST_ASSERT_FALSE(exit_hold_update(h, true, 220, 310, 0));
    TEST_ASSERT_FALSE(exit_hold_update(h, true, 220, 310, 999));
    TEST_ASSERT_TRUE(exit_hold_update(h, true, 220, 310, 1000));
}
void test_hold_fires_once() {
    ExitHold h;
    exit_hold_update(h, true, 220, 310, 0);
    TEST_ASSERT_TRUE(exit_hold_update(h, true, 220, 310, 1200));
    TEST_ASSERT_FALSE(exit_hold_update(h, true, 220, 310, 2500));
}
void test_hold_lift_resets() {
    ExitHold h;
    exit_hold_update(h, true, 220, 310, 0);
    exit_hold_update(h, false, 0, 0, 500);
    exit_hold_update(h, true, 220, 310, 600);
    TEST_ASSERT_FALSE(exit_hold_update(h, true, 220, 310, 1500));
    TEST_ASSERT_TRUE(exit_hold_update(h, true, 220, 310, 1600));
}
void test_hold_outside_corner_resets() {
    ExitHold h;
    exit_hold_update(h, true, 220, 310, 0);
    TEST_ASSERT_FALSE(exit_hold_update(h, true, 100, 100, 800));
    TEST_ASSERT_FALSE(exit_hold_update(h, true, 220, 310, 900));
    TEST_ASSERT_FALSE(exit_hold_update(h, true, 220, 310, 1800));
    TEST_ASSERT_TRUE(exit_hold_update(h, true, 220, 310, 1900));
}
void test_hold_millis_wraparound() {
    ExitHold h;
    exit_hold_update(h, true, 220, 310, 0xFFFFFE00u);
    TEST_ASSERT_TRUE(exit_hold_update(h, true, 220, 310, 0x00000200u));
}

// Tela em pe (Marauder 240x320): "sair" no canto inferior direito dessa tela
void test_exit_hit_portrait() {
    TEST_ASSERT_TRUE(exit_hit_wh(214, 311, 240, 320));
    TEST_ASSERT_TRUE(exit_hit_wh(239, 319, 240, 320));
    TEST_ASSERT_FALSE(exit_hit_wh(290, 227, 240, 320));
    TEST_ASSERT_FALSE(exit_hit_wh(214, 200, 240, 320));
}
void test_exit_hit_wh_landscape_matches_exit_hit() {
    TEST_ASSERT_TRUE(exit_hit_wh(294, 227, 320, 240));
    TEST_ASSERT_FALSE(exit_hit_wh(265, 227, 320, 240));
}
void test_hold_portrait() {
    ExitHold h;
    exit_hold_update_wh(h, true, 220, 310, 0, 240, 320);
    TEST_ASSERT_TRUE(exit_hold_update_wh(h, true, 220, 310, 1000, 240, 320));
}

// "sair" por botao fisico (GPIO 4 para GND)
void test_button_fires_after_hold_time() {
    ExitHold h;
    TEST_ASSERT_FALSE(exit_button_update(h, true, 0));
    TEST_ASSERT_FALSE(exit_button_update(h, true, 999));
    TEST_ASSERT_TRUE(exit_button_update(h, true, 1000));
}
void test_button_fires_once() {
    ExitHold h;
    exit_button_update(h, true, 0);
    TEST_ASSERT_TRUE(exit_button_update(h, true, 1200));
    TEST_ASSERT_FALSE(exit_button_update(h, true, 3000));
}
void test_button_release_resets() {
    ExitHold h;
    exit_button_update(h, true, 0);
    exit_button_update(h, false, 500);  // soltou antes de 1 s
    TEST_ASSERT_FALSE(exit_button_update(h, true, 600));
    TEST_ASSERT_FALSE(exit_button_update(h, true, 1500));
    TEST_ASSERT_TRUE(exit_button_update(h, true, 1600));
}
void test_button_short_press_never_fires() {
    ExitHold h;
    for (uint32_t t = 0; t < 5000; t += 300) {  // aperta 300 ms, solta, repete
        TEST_ASSERT_FALSE(exit_button_update(h, true, t));
        TEST_ASSERT_FALSE(exit_button_update(h, false, t + 150));
    }
}
void test_button_millis_wraparound() {
    ExitHold h;
    exit_button_update(h, true, 0xFFFFFE00u);
    TEST_ASSERT_TRUE(exit_button_update(h, true, 0x00000200u));
}
void test_rst_tap_quick_press_on_release() {
    RstTap t;
    TEST_ASSERT_FALSE(rst_tap_update(t, true, 0));    // uma leitura so
    TEST_ASSERT_FALSE(rst_tap_update(t, false, 10));  // soltou, ainda filtrando
    TEST_ASSERT_TRUE(rst_tap_update(t, false, 30));   // soltura firme = voltar
    TEST_ASSERT_FALSE(rst_tap_update(t, false, 60));  // so uma vez
}
void test_rst_tap_bounce_single() {
    RstTap t;
    rst_tap_update(t, true, 0);
    TEST_ASSERT_FALSE(rst_tap_update(t, false, 10));
    TEST_ASSERT_FALSE(rst_tap_update(t, true, 20));   // repique
    TEST_ASSERT_FALSE(rst_tap_update(t, false, 80));
    TEST_ASSERT_TRUE(rst_tap_update(t, false, 100));
    TEST_ASSERT_FALSE(rst_tap_update(t, false, 200));
}
void test_rst_tap_hold_is_not_back() {
    RstTap t;
    rst_tap_update(t, true, 0);
    rst_tap_update(t, true, 1200);
    rst_tap_update(t, false, 1210);
    TEST_ASSERT_FALSE(rst_tap_update(t, false, 1240));
}
void test_button_can_fire_again_after_release() {
    ExitHold h;
    exit_button_update(h, true, 0);
    TEST_ASSERT_TRUE(exit_button_update(h, true, 1000));
    exit_button_update(h, false, 1100);
    exit_button_update(h, true, 2000);
    TEST_ASSERT_TRUE(exit_button_update(h, true, 3000));
}
void test_button_pin_is_gpio4() {
    TEST_ASSERT_EQUAL_INT(4, EXIT_BUTTON_PIN);
    TEST_ASSERT_EQUAL_INT(PIN_EXIT_BTN, EXIT_BUTTON_PIN);  // pinout_config.h e exit_logic.h concordam
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_exit_hit_center);
    RUN_TEST(test_exit_hit_padding);
    RUN_TEST(test_exit_hit_corner_extreme);
    RUN_TEST(test_exit_miss_far);
    RUN_TEST(test_hold_fires_after_hold_time);
    RUN_TEST(test_hold_fires_once);
    RUN_TEST(test_hold_lift_resets);
    RUN_TEST(test_hold_outside_corner_resets);
    RUN_TEST(test_hold_millis_wraparound);
    RUN_TEST(test_exit_hit_portrait);
    RUN_TEST(test_exit_hit_wh_landscape_matches_exit_hit);
    RUN_TEST(test_hold_portrait);
    RUN_TEST(test_button_fires_after_hold_time);
    RUN_TEST(test_button_fires_once);
    RUN_TEST(test_button_release_resets);
    RUN_TEST(test_button_short_press_never_fires);
    RUN_TEST(test_button_millis_wraparound);
    RUN_TEST(test_button_can_fire_again_after_release);
    RUN_TEST(test_button_pin_is_gpio4);
    RUN_TEST(test_rst_tap_quick_press_on_release);
    RUN_TEST(test_rst_tap_bounce_single);
    RUN_TEST(test_rst_tap_hold_is_not_back);
    return UNITY_END();
}
