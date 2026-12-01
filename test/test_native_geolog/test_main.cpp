#include <unity.h>
#include "geo_log.h"
#include "exit_logic.h"

void setUp() {}
void tearDown() {}

void test_filename_with_time() {
    char b[40];
    geo_log_filename(b, sizeof(b), true, 2026, 11, 30, 14, 32, 5, 0);
    TEST_ASSERT_EQUAL_STRING("/geo/20261130_143205.csv", b);
}

void test_filename_without_time() {
    char b[40];
    geo_log_filename(b, sizeof(b), false, 0, 0, 0, 0, 0, 0, 7);
    TEST_ASSERT_EQUAL_STRING("/geo/semhora_0007.csv", b);
}

void test_log_line() {
    char b[96];
    geo_log_line(b, sizeof(b), 14, 32, 5, -23.55052, -46.633308, 760.04, 8, 1.23);
    TEST_ASSERT_EQUAL_STRING("14:32:05,-23.550520,-46.633308,760.0,8,1.2", b);
}

void test_header_matches_history_signature() {
    TEST_ASSERT_EQUAL_STRING("utc,lat,lon,alt_m,sats,hdop", GEO_LOG_HEADER);
}

void test_distance_same_point_is_zero() {
    TEST_ASSERT_EQUAL_DOUBLE(0.0, geo_distance_m(-23.5, -46.6, -23.5, -46.6));
}

void test_distance_one_degree_latitude() {
    TEST_ASSERT_DOUBLE_WITHIN(1.0, 111195.0, geo_distance_m(0.0, 0.0, 1.0, 0.0));
}

void test_rect_hit_inside_and_padding() {
    TEST_ASSERT_TRUE(rect_hit(10, 230, 4, 218, 44, 18, 6));
    TEST_ASSERT_TRUE(rect_hit(0, 213, 4, 218, 44, 18, 6));   // padding a esquerda/cima
    TEST_ASSERT_FALSE(rect_hit(55, 230, 4, 218, 44, 18, 6));  // passou da direita+pad
    TEST_ASSERT_FALSE(rect_hit(20, 200, 4, 218, 44, 18, 6));  // acima
}

void test_exit_hit_still_uses_exit_button() {
    TEST_ASSERT_TRUE(exit_hit(290, 227));
    TEST_ASSERT_FALSE(exit_hit(20, 227));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_filename_with_time);
    RUN_TEST(test_filename_without_time);
    RUN_TEST(test_log_line);
    RUN_TEST(test_header_matches_history_signature);
    RUN_TEST(test_distance_same_point_is_zero);
    RUN_TEST(test_distance_one_degree_latitude);
    RUN_TEST(test_rect_hit_inside_and_padding);
    RUN_TEST(test_exit_hit_still_uses_exit_button);
    return UNITY_END();
}
