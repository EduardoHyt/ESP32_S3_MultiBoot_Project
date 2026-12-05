#include <unity.h>
#include "touch_logic.h"

void setUp() {}
void tearDown() {}

static void assert_point(uint16_t x, uint16_t y, TouchPoint p) {
    TEST_ASSERT_EQUAL_UINT16(x, p.x);
    TEST_ASSERT_EQUAL_UINT16(y, p.y);
}

void test_map_swap_only() { assert_point(300, 10, touch_map(10, 300, true, false, false)); }
void test_map_swap_invert_y() { assert_point(300, 229, touch_map(10, 300, true, false, true)); }
void test_map_invert_x() { assert_point(319, 0, touch_map(0, 0, true, true, false)); }
void test_map_clamps_out_of_range() { assert_point(319, 239, touch_map(500, 900, true, false, false)); }

void test_tap_rising_edge() {
    TapDetector d;
    TEST_ASSERT_FALSE(tap_update(d, false, 0));
    TEST_ASSERT_TRUE(tap_update(d, true, 200));
}

void test_tap_held_finger_single_tap() {
    TapDetector d;
    tap_update(d, false, 0);
    TEST_ASSERT_TRUE(tap_update(d, true, 200));
    for (uint32_t t = 250; t <= 2000; t += 50) TEST_ASSERT_FALSE(tap_update(d, true, t));
}

void test_tap_finger_down_at_start_ignored() {
    TapDetector d;
    TEST_ASSERT_FALSE(tap_update(d, true, 0));
    TEST_ASSERT_FALSE(tap_update(d, true, 100));
    TEST_ASSERT_FALSE(tap_update(d, false, 150));
    TEST_ASSERT_TRUE(tap_update(d, true, 400));
}

void test_tap_min_interval() {
    TapDetector d;
    tap_update(d, false, 900);
    TEST_ASSERT_TRUE(tap_update(d, true, 1000));
    TEST_ASSERT_FALSE(tap_update(d, false, 1050));
    TEST_ASSERT_FALSE(tap_update(d, true, 1100));
    TEST_ASSERT_FALSE(tap_update(d, false, 1150));
    TEST_ASSERT_TRUE(tap_update(d, true, 1200));
}

void test_tap_millis_wraparound() {
    TapDetector d;
    d.lastTapMs = 0xFFFFFF00u;
    tap_update(d, false, 0xFFFFFFF0u);
    TEST_ASSERT_TRUE(tap_update(d, true, 0x00000100u));
}

void test_sample_error_keeps_state() {
    TapDetector d;
    tap_update_sample(d, TouchSample::Up, 0);
    TEST_ASSERT_TRUE(tap_update_sample(d, TouchSample::Down, 200));
    TEST_ASSERT_FALSE(tap_update_sample(d, TouchSample::Error, 260));
    TEST_ASSERT_FALSE(tap_update_sample(d, TouchSample::Down, 300));
}

void test_sample_error_then_up_then_down() {
    TapDetector d;
    tap_update_sample(d, TouchSample::Up, 0);
    TEST_ASSERT_TRUE(tap_update_sample(d, TouchSample::Down, 200));
    TEST_ASSERT_FALSE(tap_update_sample(d, TouchSample::Error, 260));
    TEST_ASSERT_FALSE(tap_update_sample(d, TouchSample::Up, 400));
    TEST_ASSERT_TRUE(tap_update_sample(d, TouchSample::Down, 600));
}

void test_latch_keeps_first() {
    TapLatch l;
    uint16_t x = 0, y = 0;
    latch_put(l, 1, 2);
    latch_put(l, 3, 4);
    TEST_ASSERT_TRUE(latch_take(l, &x, &y));
    TEST_ASSERT_EQUAL_UINT16(1, x);
    TEST_ASSERT_EQUAL_UINT16(2, y);
    TEST_ASSERT_FALSE(latch_take(l, &x, &y));
}

// ---------- Arraste (mapa) ----------
void test_drag_tap_parado() {
    DragState s;
    TEST_ASSERT_EQUAL(DragEv::None, drag_update(s, true, 50, 50).ev);
    TEST_ASSERT_EQUAL(DragEv::None, drag_update(s, true, 50, 50).ev);
    DragOut o = drag_update(s, false, 0, 0);
    TEST_ASSERT_EQUAL(DragEv::Tap, o.ev);
    TEST_ASSERT_EQUAL(50, o.x);
    TEST_ASSERT_EQUAL(50, o.y);
}
void test_drag_tap_tremido() {
    DragState s;
    drag_update(s, true, 50, 50);
    TEST_ASSERT_EQUAL(DragEv::None, drag_update(s, true, 53, 52).ev);
    DragOut o = drag_update(s, false, 0, 0);
    TEST_ASSERT_EQUAL(DragEv::Tap, o.ev);
    TEST_ASSERT_EQUAL(50, o.x);
    TEST_ASSERT_EQUAL(50, o.y);
}
void test_drag_move() {
    DragState s;
    drag_update(s, true, 50, 50);
    DragOut o = drag_update(s, true, 60, 50);
    TEST_ASSERT_EQUAL(DragEv::Move, o.ev);
    TEST_ASSERT_EQUAL(10, o.dx);
    TEST_ASSERT_EQUAL(0, o.dy);
    o = drag_update(s, true, 65, 52);
    TEST_ASSERT_EQUAL(DragEv::Move, o.ev);
    TEST_ASSERT_EQUAL(5, o.dx);
    TEST_ASSERT_EQUAL(2, o.dy);
    TEST_ASSERT_EQUAL(DragEv::None, drag_update(s, false, 0, 0).ev);
}
void test_drag_tap_depois_de_arraste() {
    DragState s;
    drag_update(s, true, 50, 50);
    drag_update(s, true, 90, 80);
    drag_update(s, false, 0, 0);
    TEST_ASSERT_EQUAL(DragEv::None, drag_update(s, true, 20, 220).ev);
    DragOut o = drag_update(s, false, 0, 0);
    TEST_ASSERT_EQUAL(DragEv::Tap, o.ev);
    TEST_ASSERT_EQUAL(20, o.x);
    TEST_ASSERT_EQUAL(220, o.y);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_map_swap_only);
    RUN_TEST(test_map_swap_invert_y);
    RUN_TEST(test_map_invert_x);
    RUN_TEST(test_map_clamps_out_of_range);
    RUN_TEST(test_tap_rising_edge);
    RUN_TEST(test_tap_held_finger_single_tap);
    RUN_TEST(test_tap_finger_down_at_start_ignored);
    RUN_TEST(test_tap_min_interval);
    RUN_TEST(test_tap_millis_wraparound);
    RUN_TEST(test_sample_error_keeps_state);
    RUN_TEST(test_sample_error_then_up_then_down);
    RUN_TEST(test_latch_keeps_first);
    RUN_TEST(test_drag_tap_parado);
    RUN_TEST(test_drag_tap_tremido);
    RUN_TEST(test_drag_move);
    RUN_TEST(test_drag_tap_depois_de_arraste);
    return UNITY_END();
}
