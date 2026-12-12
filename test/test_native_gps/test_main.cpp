#include <unity.h>
#include <string.h>
#include "gps_logic.h"

void setUp() {}
void tearDown() {}

void test_gps_no_sentences() { TEST_ASSERT_TRUE(gps_state(0, 0, false, 0) == GpsState::NoData); }
void test_gps_searching() { TEST_ASSERT_TRUE(gps_state(5, 500, false, 0) == GpsState::Searching); }
void test_gps_fix() { TEST_ASSERT_TRUE(gps_state(5, 500, true, 800) == GpsState::Fix); }
void test_gps_stale_becomes_no_data() { TEST_ASSERT_TRUE(gps_state(50, 3001, true, 800) == GpsState::NoData); }
void test_gps_old_location_is_searching() { TEST_ASSERT_TRUE(gps_state(50, 200, true, 5000) == GpsState::Searching); }
void test_gps_labels() {
    TEST_ASSERT_EQUAL_STRING("SEM DADOS", gps_state_label(GpsState::NoData));
    TEST_ASSERT_EQUAL_STRING("BUSCANDO SATS", gps_state_label(GpsState::Searching));
    TEST_ASSERT_EQUAL_STRING("FIX OK", gps_state_label(GpsState::Fix));
}

void test_status_line_fix() {
    char b[64];
    gps_status_line(b, sizeof(b), GpsState::Fix, true, 7, true, 12, 3, 9);
    TEST_ASSERT_EQUAL_STRING("GPS: FIX OK   SATS: 7   09:03:09 BRT", b);
}
void test_status_line_no_data_hides_stale() {
    char b[64];
    gps_status_line(b, sizeof(b), GpsState::NoData, true, 7, true, 12, 3, 9);
    TEST_ASSERT_EQUAL_STRING("GPS: SEM DADOS   SATS: --   --:--:-- BRT", b);
}
void test_status_line_searching_no_time() {
    char b[64];
    gps_status_line(b, sizeof(b), GpsState::Searching, true, 3, false, 0, 0, 0);
    TEST_ASSERT_EQUAL_STRING("GPS: BUSCANDO SATS   SATS: 3   --:--:-- BRT", b);
}

void test_hora_de_brasilia() {
    TEST_ASSERT_EQUAL_UINT8(22, hour_br(1));
    TEST_ASSERT_EQUAL_UINT8(12, hour_br(15));
    TEST_ASSERT_EQUAL_UINT8(0, hour_br(3));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_gps_no_sentences);
    RUN_TEST(test_gps_searching);
    RUN_TEST(test_gps_fix);
    RUN_TEST(test_gps_stale_becomes_no_data);
    RUN_TEST(test_gps_old_location_is_searching);
    RUN_TEST(test_gps_labels);
    RUN_TEST(test_status_line_fix);
    RUN_TEST(test_status_line_no_data_hides_stale);
    RUN_TEST(test_status_line_searching_no_time);
    RUN_TEST(test_hora_de_brasilia);
    return UNITY_END();
}
