#include <unity.h>
#include "touch_logic.h"

void setUp() {}
void tearDown() {}

static void assert_point(uint16_t x, uint16_t y, TouchPoint p) {
    TEST_ASSERT_EQUAL_UINT16(x, p.x);
    TEST_ASSERT_EQUAL_UINT16(y, p.y);
}

static const XptCal CAL = {200, 3800, 300, 3700, true, false, false};

void test_xpt_map_corners() {
    assert_point(0, 0, xpt_map(300, 200, CAL));      // swap: X da tela vem do Y cru
    assert_point(319, 239, xpt_map(3700, 3800, CAL));
}
void test_xpt_map_middle() { assert_point(159, 119, xpt_map(2000, 2000, CAL)); }
void test_xpt_map_clamps_out_of_range() {
    assert_point(0, 0, xpt_map(0, 0, CAL));
    assert_point(319, 239, xpt_map(4095, 4095, CAL));
}
void test_xpt_map_invert() {
    XptCal c = CAL;
    c.invertX = true;
    c.invertY = true;
    assert_point(319, 239, xpt_map(300, 200, c));
}
void test_xpt_map_no_swap() {
    XptCal c = {200, 3800, 300, 3700, false, false, false};
    assert_point(319, 0, xpt_map(3800, 300, c));
}
// Em pe: x_deitado = y_em_pe, y_deitado = 239 - x_em_pe
void test_xpt_to_portrait() {
    assert_point(239, 0, xpt_to_portrait({0, 0}));      // canto sup. esq. deitado -> sup. dir. em pe
    assert_point(0, 319, xpt_to_portrait({319, 239}));  // inf. dir. deitado -> inf. esq. em pe
    assert_point(0, 0, xpt_to_portrait({0, 239}));
    assert_point(239, 319, xpt_to_portrait({319, 0}));
}
void test_xpt_scale_bad_cal() { TEST_ASSERT_EQUAL_UINT16(0, xpt_scale(2000, 3000, 3000, 319)); }
void test_xpt_classify() {
    TEST_ASSERT_TRUE(xpt_classify(0, 2000, 2000) == TouchSample::Up);
    TEST_ASSERT_TRUE(xpt_classify(399, 2000, 2000) == TouchSample::Up);
    TEST_ASSERT_TRUE(xpt_classify(400, 2000, 2000) == TouchSample::Down);
    TEST_ASSERT_TRUE(xpt_classify(2500, 4095, 0) == TouchSample::Down);
}
void test_xpt_classify_no_chip() {  // MISO so em 1: cru 8191 e a TFT_eSPI devolve z 0
    TEST_ASSERT_TRUE(xpt_classify(0, 8191, 8191) == TouchSample::Error);
    TEST_ASSERT_TRUE(xpt_classify(900, 4096, 100) == TouchSample::Error);
}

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

// Painel simulado: cru X cresce com o Y da tela (troca), cru Y cai com o X da tela (invertido).
static void corners_from(const XptCal& truth, uint16_t rx[4], uint16_t ry[4]) {
    const uint16_t sx[4] = {10, 309, 10, 309}, sy[4] = {10, 10, 229, 229};
    for (int i = 0; i < 4; i++) {
        // inverso de xpt_map para o caso swap + invertX
        uint32_t a = truth.xMin + (uint32_t)(319 - sx[i]) * (truth.xMax - truth.xMin) / 319;
        uint32_t b = truth.yMin + (uint32_t)sy[i] * (truth.yMax - truth.yMin) / 239;
        ry[i] = (uint16_t)a;
        rx[i] = (uint16_t)b;
    }
}
void test_cal_from_corners_swap_invert() {
    XptCal truth = {250, 3850, 350, 3750, true, true, false};
    uint16_t rx[4], ry[4];
    corners_from(truth, rx, ry);
    XptCal c = xpt_cal_from_corners(rx, ry);
    TEST_ASSERT_TRUE(c.swapXY);
    TEST_ASSERT_TRUE(c.invertX);
    TEST_ASSERT_FALSE(c.invertY);
    TEST_ASSERT_UINT16_WITHIN(15, 250, c.xMin);
    TEST_ASSERT_UINT16_WITHIN(15, 3850, c.xMax);
    TEST_ASSERT_UINT16_WITHIN(15, 350, c.yMin);
    TEST_ASSERT_UINT16_WITHIN(15, 3750, c.yMax);
    for (int i = 0; i < 4; i++) {  // as cruzes caem onde foram desenhadas
        TouchPoint p = xpt_map(rx[i], ry[i], c);
        TEST_ASSERT_UINT16_WITHIN(2, (i % 2) ? 309 : 10, p.x);
        TEST_ASSERT_UINT16_WITHIN(2, (i < 2) ? 10 : 229, p.y);
    }
}
void test_cal_from_corners_plain() {
    const uint16_t rx[4] = {400, 3600, 400, 3600}, ry[4] = {500, 500, 3500, 3500};
    XptCal c = xpt_cal_from_corners(rx, ry);
    TEST_ASSERT_FALSE(c.swapXY);
    TEST_ASSERT_FALSE(c.invertX);
    TEST_ASSERT_FALSE(c.invertY);
    TEST_ASSERT_UINT16_WITHIN(2, 400 - 3200 * 10 / 299, c.xMin);
    TEST_ASSERT_UINT16_WITHIN(2, 500 - 3000 * 10 / 219, c.yMin);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_xpt_map_corners);
    RUN_TEST(test_xpt_map_middle);
    RUN_TEST(test_xpt_map_clamps_out_of_range);
    RUN_TEST(test_xpt_map_invert);
    RUN_TEST(test_xpt_map_no_swap);
    RUN_TEST(test_xpt_to_portrait);
    RUN_TEST(test_xpt_scale_bad_cal);
    RUN_TEST(test_xpt_classify);
    RUN_TEST(test_xpt_classify_no_chip);
    RUN_TEST(test_cal_from_corners_swap_invert);
    RUN_TEST(test_cal_from_corners_plain);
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
