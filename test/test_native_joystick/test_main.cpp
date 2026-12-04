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

// ---------- Foco: proximo alvo na direcao ----------

// Mesmo layout de MENU_TARGETS no main.cpp; os centros caem nas zonas do handleLauncherTouch.
static const FocusRect MENU[] = {
    {20, 50, 120, 30},  {180, 50, 120, 30},   // 0 BRUCE, 1 GHOST
    {20, 160, 120, 30}, {180, 160, 120, 30},  // 2 MARAUDER, 3 MAPA
    {60, 100, 40, 14},  {220, 100, 40, 14},   // 4 (i) Bruce, 5 (i) Ghost
    {60, 211, 40, 14},  {220, 211, 40, 14},   // 6 (i) Marauder, 7 (i) Mapa
    {20, 2, 120, 14},                         // 8 titulo (POST)
};
const int MENU_N = 9;

void test_move_right_and_down() {
    TEST_ASSERT_EQUAL(1, focus_move(MENU, MENU_N, 0, JoyEvent::Right));
    TEST_ASSERT_EQUAL(4, focus_move(MENU, MENU_N, 0, JoyEvent::Down));
    TEST_ASSERT_EQUAL(2, focus_move(MENU, MENU_N, 4, JoyEvent::Down));
    TEST_ASSERT_EQUAL(8, focus_move(MENU, MENU_N, 0, JoyEvent::Up));
}
// Sem alvo na direcao: fica onde esta (no menu o LFT nao faz nada).
void test_left_without_target_keeps_index() {
    TEST_ASSERT_EQUAL(0, focus_move(MENU, MENU_N, 0, JoyEvent::Left));
    TEST_ASSERT_EQUAL(6, focus_move(MENU, MENU_N, 6, JoyEvent::Down));
}
void test_move_from_no_focus() {
    TEST_ASSERT_EQUAL(0, focus_move(MENU, MENU_N, -1, JoyEvent::Down));
}
// Lista do historico que encolheu: indice antigo fora da faixa volta ao 0.
void test_move_clamps_stale_index() {
    TEST_ASSERT_EQUAL(0, focus_move(MENU, 3, 7, JoyEvent::Up));
    TEST_ASSERT_EQUAL(-1, focus_move(MENU, 0, 2, JoyEvent::Up));
}
void test_select_keeps_index() {
    TEST_ASSERT_EQUAL(5, focus_move(MENU, MENU_N, 5, JoyEvent::Select));
}
void test_center() {
    uint16_t x, y;
    focus_center(MENU[4], &x, &y);
    TEST_ASSERT_EQUAL(80, x);
    TEST_ASSERT_EQUAL(107, y);
}

// Lista [linhas..., ACIMA, ABAIXO, sair] que muda o numero de linhas ao trocar de pagina:
// o botao focado continua o mesmo botao.
void test_keep_role_button_after_page_change() {
    TEST_ASSERT_EQUAL(8, focus_keep_role(9, 8, 7));  // ABAIXO continua ABAIXO (nao vira "sair")
    TEST_ASSERT_EQUAL(8, focus_keep_role(3, 3, 8));  // ACIMA continua ACIMA (nao vira linha 3)
    TEST_ASSERT_EQUAL(4, focus_keep_role(10, 8, 2)); // sair continua sair
}
void test_keep_role_row_clamped() {
    TEST_ASSERT_EQUAL(2, focus_keep_role(5, 8, 3));
    TEST_ASSERT_EQUAL(0, focus_keep_role(5, 8, 0));  // sem linhas: 1o botao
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
    RUN_TEST(test_move_right_and_down);
    RUN_TEST(test_left_without_target_keeps_index);
    RUN_TEST(test_move_from_no_focus);
    RUN_TEST(test_move_clamps_stale_index);
    RUN_TEST(test_select_keeps_index);
    RUN_TEST(test_center);
    RUN_TEST(test_keep_role_button_after_page_change);
    RUN_TEST(test_keep_role_row_clamped);
    return UNITY_END();
}
