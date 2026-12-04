#include <unity.h>
#include "joystick_logic.h"

void setUp() {}
void tearDown() {}

// ---------- Debounce e eventos ----------

void test_press_after_debounce() {
    JoyState s;
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_UP, 0));
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_UP, 29));
    TEST_ASSERT_EQUAL(JoyEvent::Up, joy_update(s, JOY_UP, 30));
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_UP, 40));
}

// Repique de alguns ms ao apertar: um evento so.
void test_bounce_single_event() {
    JoyState s;
    joy_update(s, JOY_MID, 0);
    joy_update(s, 0, 10);
    joy_update(s, JOY_MID, 15);
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_MID, 40));
    TEST_ASSERT_EQUAL(JoyEvent::Select, joy_update(s, JOY_MID, 45));
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_MID, 60));
}

void test_release_no_event() {
    JoyState s;
    joy_update(s, JOY_RIGHT, 0);
    joy_update(s, JOY_RIGHT, 30);
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, 0, 100));
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, 0, 130));
}

void test_repeat_up_down() {
    JoyState s;
    joy_update(s, JOY_DOWN, 0);
    TEST_ASSERT_EQUAL(JoyEvent::Down, joy_update(s, JOY_DOWN, 30));
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_DOWN, 429));
    TEST_ASSERT_EQUAL(JoyEvent::Down, joy_update(s, JOY_DOWN, 430));
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_DOWN, 549));
    TEST_ASSERT_EQUAL(JoyEvent::Down, joy_update(s, JOY_DOWN, 550));
}

// Segurar o MID nao pode abrir o item varias vezes.
void test_mid_no_repeat() {
    JoyState s;
    int n = 0;
    for (uint32_t t = 0; t <= 2000; t += 10)
        if (joy_update(s, JOY_MID, t) == JoyEvent::Select) n++;
    TEST_ASSERT_EQUAL(1, n);
}

void test_left_right_no_repeat() {
    JoyState s;
    int n = 0;
    for (uint32_t t = 0; t <= 2000; t += 10)
        if (joy_update(s, JOY_LEFT, t) != JoyEvent::None) n++;
    TEST_ASSERT_EQUAL(1, n);
}

void test_two_directions_none() {
    JoyState s;
    for (uint32_t t = 0; t <= 1000; t += 10)
        TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_UP | JOY_LEFT, t));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_press_after_debounce);
    RUN_TEST(test_bounce_single_event);
    RUN_TEST(test_release_no_event);
    RUN_TEST(test_repeat_up_down);
    RUN_TEST(test_mid_no_repeat);
    RUN_TEST(test_left_right_no_repeat);
    RUN_TEST(test_two_directions_none);
    return UNITY_END();
}
