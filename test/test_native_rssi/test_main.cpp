#include <unity.h>
#include "rssi_logic.h"

void setUp() {}
void tearDown() {}

void test_rssi_valido(void) {
    int r = 0;
    TEST_ASSERT_TRUE(wigle_rssi("AA:BB,SSID,WPA2,2026,6,-72", 5, &r));
    TEST_ASSERT_EQUAL_INT(-72, r);
}

void test_rssi_vazio_ignorado(void) {
    int r = 0;
    TEST_ASSERT_FALSE(wigle_rssi("AA:BB,SSID,WPA2,2026,6,", 5, &r));
}

void test_rssi_fora_de_faixa(void) {
    int r = 0;
    TEST_ASSERT_FALSE(wigle_rssi("AA:BB,SSID,WPA2,2026,6,+5", 5, &r));
    TEST_ASSERT_FALSE(wigle_rssi("AA:BB,SSID,WPA2,2026,6,-200", 5, &r));
}

void test_distancia_referencia(void) {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, estimate_distance_m(-59));
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 10.0f, estimate_distance_m(-79));
}

void test_cor_por_faixa(void) {
    TEST_ASSERT_EQUAL_HEX16(0x07E0, rssi_color(-50));   // forte: verde
    TEST_ASSERT_EQUAL_HEX16(0x07E0, rssi_color(-60));
    TEST_ASSERT_EQUAL_HEX16(0xFFE0, rssi_color(-61));   // medio: amarelo
    TEST_ASSERT_EQUAL_HEX16(0xFFE0, rssi_color(-75));
    TEST_ASSERT_EQUAL_HEX16(0xF800, rssi_color(-76));   // fraco: vermelho
    TEST_ASSERT_EQUAL_HEX16(0xF800, rssi_color(-120));
}

int main(int argc, char** argv) {
    (void)argc; (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_cor_por_faixa);
    RUN_TEST(test_rssi_valido);
    RUN_TEST(test_rssi_vazio_ignorado);
    RUN_TEST(test_rssi_fora_de_faixa);
    RUN_TEST(test_distancia_referencia);
    return UNITY_END();
}
