#include <unity.h>
#include "../../include/live_load.h"

struct Pt { int32_t x17, y17; };
static const LiveSquare A{0, 0, 100, true}, B{150, 0, 100, true}, NADA{0, 0, 0, false};

void setUp() {}
void tearDown() {}

void test_borda() {
    TEST_ASSERT_TRUE(live_in(A, 100, -100));
    TEST_ASSERT_FALSE(live_in(A, 101, 0));
}
void test_guarda_so_o_que_e_novo() {
    TEST_ASSERT_TRUE(live_add(B, A, 200, 0));   // so no novo
    TEST_ASSERT_FALSE(live_add(B, A, 80, 0));   // nos dois: ja esta na lista
    TEST_ASSERT_FALSE(live_add(B, A, 0, 0));    // so no antigo
}
void test_sem_carga_anterior_guarda_tudo() { TEST_ASSERT_TRUE(live_add(B, NADA, 80, 0)); }
void test_prune_mantem_a_ordem() {
    Pt p[] = {{0, 0}, {60, 0}, {-50, 0}, {90, 10}};
    TEST_ASSERT_EQUAL_INT(2, live_prune(p, 4, B, A));
    TEST_ASSERT_EQUAL_INT32(60, p[0].x17);
    TEST_ASSERT_EQUAL_INT32(90, p[1].x17);
}
void test_prune_zera_se_a_anterior_nao_terminou() {
    Pt p[] = {{60, 0}};
    TEST_ASSERT_EQUAL_INT(0, live_prune(p, 1, B, NADA));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_borda);
    RUN_TEST(test_guarda_so_o_que_e_novo);
    RUN_TEST(test_sem_carga_anterior_guarda_tudo);
    RUN_TEST(test_prune_mantem_a_ordem);
    RUN_TEST(test_prune_zera_se_a_anterior_nao_terminou);
    return UNITY_END();
}
