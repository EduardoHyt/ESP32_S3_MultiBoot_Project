#include <unity.h>
#include "geo_source.h"

void setUp(void) {}
void tearDown(void) {}

void test_aceita_wigle_marauder(void) {
    TEST_ASSERT_TRUE(geo_source_accepted("wardrive_20261202_101500.csv"));
}

void test_aceita_trajeto_launcher(void) {
    TEST_ASSERT_TRUE(geo_source_accepted("20261202_101500.csv"));
}

void test_rejeita_ghost(void) {
    TEST_ASSERT_FALSE(geo_source_accepted("ghost_scan_01.csv"));
    TEST_ASSERT_FALSE(geo_source_accepted("GHOST_scan.CSV"));
}

void test_rejeita_nao_csv(void) {
    TEST_ASSERT_FALSE(geo_source_accepted("notas.txt"));
}

int main(int argc, char** argv) {
    (void)argc; (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_aceita_wigle_marauder);
    RUN_TEST(test_aceita_trajeto_launcher);
    RUN_TEST(test_rejeita_ghost);
    RUN_TEST(test_rejeita_nao_csv);
    return UNITY_END();
}
