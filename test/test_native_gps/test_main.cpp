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

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_gps_no_sentences);
    RUN_TEST(test_gps_searching);
    RUN_TEST(test_gps_fix);
    RUN_TEST(test_gps_stale_becomes_no_data);
    RUN_TEST(test_gps_old_location_is_searching);
    RUN_TEST(test_gps_labels);
    return UNITY_END();
}
