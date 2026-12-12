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
    {20, 2, 120, 14},                         // 4 titulo (POST)
};
const int MENU_N = 5;

void test_move_right_and_down() {
    TEST_ASSERT_EQUAL(1, focus_move(MENU, MENU_N, 0, JoyEvent::Right));
    TEST_ASSERT_EQUAL(2, focus_move(MENU, MENU_N, 0, JoyEvent::Down));
    TEST_ASSERT_EQUAL(3, focus_move(MENU, MENU_N, 1, JoyEvent::Down));
    TEST_ASSERT_EQUAL(4, focus_move(MENU, MENU_N, 0, JoyEvent::Up));
    TEST_ASSERT_EQUAL(4, focus_move(MENU, MENU_N, 1, JoyEvent::Up));  // GHOST sobe ao titulo
}
// Sem alvo na direcao: fica onde esta (no menu o LFT nao faz nada).
void test_left_without_target_keeps_index() {
    TEST_ASSERT_EQUAL(0, focus_move(MENU, MENU_N, 0, JoyEvent::Left));
    TEST_ASSERT_EQUAL(2, focus_move(MENU, MENU_N, 2, JoyEvent::Down));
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
    TEST_ASSERT_EQUAL(3, focus_move(MENU, MENU_N, 3, JoyEvent::Select));
}
void test_center() {
    uint16_t x, y;
    focus_center(MENU[0], &x, &y);
    TEST_ASSERT_EQUAL(80, x);
    TEST_ASSERT_EQUAL(65, y);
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

// Toque so vale perto do alvo (retangulo + margem); fora de todos: -1.
void test_hit_inside_and_margin() {
    TEST_ASSERT_EQUAL(0, focus_hit(MENU, MENU_N, 80, 65, 10));    // centro do BRUCE
    TEST_ASSERT_EQUAL(0, focus_hit(MENU, MENU_N, 11, 41, 10));    // dentro da margem
    TEST_ASSERT_EQUAL(3, focus_hit(MENU, MENU_N, 240, 175, 10));  // MAPA
    TEST_ASSERT_EQUAL(4, focus_hit(MENU, MENU_N, 30, 8, 10));     // titulo
}
void test_hit_outside_is_none() {
    TEST_ASSERT_EQUAL(-1, focus_hit(MENU, MENU_N, 80, 110, 10));  // fundo do quadrante (antigo (i))
    TEST_ASSERT_EQUAL(-1, focus_hit(MENU, MENU_N, 9, 65, 10));    // logo alem da margem
    TEST_ASSERT_EQUAL(-1, focus_hit(MENU, MENU_N, 240, 220, 10)); // rodape
    TEST_ASSERT_EQUAL(-1, focus_hit(MENU, 0, 80, 65, 10));
}

// RST do modulo (GPIO 4) no launcher: evento Voltar, um so por aperto.
void test_back_event_no_repeat() {
    JoyState s;
    int n = 0;
    for (uint32_t t = 0; t <= 2000; t += 10)
        if (joy_update(s, JOY_BACK, t) == JoyEvent::Back) n++;
    TEST_ASSERT_EQUAL(1, n);
}

// Ao entrar numa lista: volta ao indice salvo se ainda valido; senao 1o alvo
// (joystick ja usado) ou sem cursor.
void test_enter_restores_saved_index() {
    TEST_ASSERT_EQUAL(3, focus_enter(3, 5, true));
    TEST_ASSERT_EQUAL(3, focus_enter(3, 5, false));
}
void test_enter_without_saved_index() {
    TEST_ASSERT_EQUAL(0, focus_enter(-1, 5, true));
    TEST_ASSERT_EQUAL(-1, focus_enter(-1, 5, false));
    TEST_ASSERT_EQUAL(0, focus_enter(7, 5, true));   // salvo fora da faixa
    TEST_ASSERT_EQUAL(-1, focus_enter(2, 0, true));  // lista vazia
}

// MID segurado 600 ms: verdadeiro uma vez so.
void test_hold_mid_uma_vez() {
    JoyState s;
    int vezes = 0;
    uint32_t primeira = 0;
    for (uint32_t t = 0; t <= 2000; t += 10) {
        JoyEvent e = joy_update(s, JOY_MID, t);
        if (t == 30) TEST_ASSERT_EQUAL(JoyEvent::Select, e);
        if (joy_hold(s, JOY_MID, t, MAP_HOLD_MS)) { if (!vezes) primeira = t; vezes++; }
    }
    TEST_ASSERT_EQUAL(1, vezes);
    TEST_ASSERT_EQUAL_UINT32(630, primeira);
}
void test_hold_soltar_antes() {
    JoyState s;
    for (uint32_t t = 0; t <= 1500; t += 10) {
        joy_update(s, t <= 400 ? JOY_MID : 0, t);
        TEST_ASSERT_FALSE(joy_hold(s, JOY_MID, t, MAP_HOLD_MS));
    }
}

// Cursor apagado sobre a grade da Geo (passo 32): pontos da grade a redesenhar.
void test_grid_repair_botao_rec() {
    GridSeg g[8];
    int n = focus_grid_repair(1, 215, 50, 24, 32, g, 8);  // contorno do cursor no REC
    TEST_ASSERT_EQUAL(4, n);
    TEST_ASSERT_EQUAL(32, g[0].x); TEST_ASSERT_EQUAL(215, g[0].y); TEST_ASSERT_EQUAL(1, g[0].len);
    TEST_ASSERT_EQUAL(32, g[1].x); TEST_ASSERT_EQUAL(238, g[1].y);
    TEST_ASSERT_EQUAL(1, g[2].x); TEST_ASSERT_EQUAL(224, g[2].y); TEST_ASSERT_FALSE(g[2].horiz);
    TEST_ASSERT_EQUAL(50, g[3].x); TEST_ASSERT_EQUAL(224, g[3].y);
}
void test_grid_repair_borda_na_linha() {
    GridSeg g[8];
    int n = focus_grid_repair(32, 64, 10, 10, 32, g, 8);
    TEST_ASSERT_EQUAL(4, n);
    TEST_ASSERT_TRUE(g[0].horiz); TEST_ASSERT_EQUAL(10, g[0].len); TEST_ASSERT_EQUAL(64, g[0].y);  // topo inteiro
    TEST_ASSERT_EQUAL(32, g[1].x); TEST_ASSERT_EQUAL(73, g[1].y); TEST_ASSERT_EQUAL(1, g[1].len);
    TEST_ASSERT_FALSE(g[2].horiz); TEST_ASSERT_EQUAL(10, g[2].len); TEST_ASSERT_EQUAL(32, g[2].x); // esquerda inteira
    TEST_ASSERT_EQUAL(41, g[3].x); TEST_ASSERT_EQUAL(64, g[3].y);
}
void test_grid_repair_limite() {
    GridSeg g[2];
    TEST_ASSERT_EQUAL(2, focus_grid_repair(1, 215, 50, 24, 32, g, 2));
}

void test_touch_zone_marauder() {
    uint16_t x = 0, y = 0;
    TEST_ASSERT_TRUE(joy_touch_zone(JOY_UP, 240, 320, &x, &y));
    TEST_ASSERT_EQUAL_UINT16(120, x);
    TEST_ASSERT_EQUAL_UINT16(53, y);   // faixa de cima: 0..105
    TEST_ASSERT_TRUE(joy_touch_zone(JOY_MID, 240, 320, &x, &y));
    TEST_ASSERT_EQUAL_UINT16(159, y);  // faixa do meio: 106..211
    TEST_ASSERT_TRUE(joy_touch_zone(JOY_RIGHT, 240, 320, &x, &y));
    TEST_ASSERT_EQUAL_UINT16(159, y);
    TEST_ASSERT_TRUE(joy_touch_zone(JOY_DOWN, 240, 320, &x, &y));
    TEST_ASSERT_EQUAL_UINT16(265, y);  // faixa de baixo: 212..319
    TEST_ASSERT_FALSE(joy_touch_zone(0, 240, 320, &x, &y));
    TEST_ASSERT_FALSE(joy_touch_zone(JOY_LEFT, 240, 320, &x, &y));
    TEST_ASSERT_FALSE(joy_touch_zone(JOY_BACK, 240, 320, &x, &y));
    TEST_ASSERT_FALSE(joy_touch_zone(JOY_UP | JOY_DOWN, 240, 320, &x, &y));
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
    RUN_TEST(test_hit_inside_and_margin);
    RUN_TEST(test_hit_outside_is_none);
    RUN_TEST(test_back_event_no_repeat);
    RUN_TEST(test_enter_restores_saved_index);
    RUN_TEST(test_enter_without_saved_index);
    RUN_TEST(test_hold_mid_uma_vez);
    RUN_TEST(test_hold_soltar_antes);
    RUN_TEST(test_grid_repair_botao_rec);
    RUN_TEST(test_grid_repair_borda_na_linha);
    RUN_TEST(test_grid_repair_limite);
    RUN_TEST(test_touch_zone_marauder);
    return UNITY_END();
}
