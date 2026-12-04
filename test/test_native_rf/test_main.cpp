#include <unity.h>
#include "rf_check.h"

void setUp() {}
void tearDown() {}

void test_cc1101_ok_values() {
    TEST_ASSERT_TRUE(cc1101_check(0x14) == ChipCheck::Ok);
    TEST_ASSERT_TRUE(cc1101_check(0x04) == ChipCheck::Ok);
    TEST_ASSERT_TRUE(cc1101_check(0x07) == ChipCheck::Ok);
    TEST_ASSERT_TRUE(cc1101_check(0x17) == ChipCheck::Ok);
}
void test_cc1101_absent() {
    TEST_ASSERT_TRUE(cc1101_check(0x00) == ChipCheck::Absent);
    TEST_ASSERT_TRUE(cc1101_check(0xFF) == ChipCheck::Absent);
}
void test_cc1101_unexpected() { TEST_ASSERT_TRUE(cc1101_check(0x55) == ChipCheck::Unexpected); }
void test_nrf24_ok_values() {
    TEST_ASSERT_TRUE(nrf24_check(1) == ChipCheck::Ok);
    TEST_ASSERT_TRUE(nrf24_check(2) == ChipCheck::Ok);
    TEST_ASSERT_TRUE(nrf24_check(3) == ChipCheck::Ok);
}
void test_nrf24_absent() {
    TEST_ASSERT_TRUE(nrf24_check(0x00) == ChipCheck::Absent);
    TEST_ASSERT_TRUE(nrf24_check(0xFF) == ChipCheck::Absent);
}
void test_nrf24_unexpected() {
    TEST_ASSERT_TRUE(nrf24_check(0x04) == ChipCheck::Unexpected);
    TEST_ASSERT_TRUE(nrf24_check(0x80) == ChipCheck::Unexpected);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_cc1101_ok_values);
    RUN_TEST(test_cc1101_absent);
    RUN_TEST(test_cc1101_unexpected);
    RUN_TEST(test_nrf24_ok_values);
    RUN_TEST(test_nrf24_absent);
    RUN_TEST(test_nrf24_unexpected);
    return UNITY_END();
}
