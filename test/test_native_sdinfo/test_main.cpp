#include <unity.h>
#include "sd_info.h"

void setUp() {}
void tearDown() {}

// Tamanho real do cartao (GB decimal, como vem escrito no cartao).
void test_ok_line_gb() {
    char s[48];
    sd_post_line(s, sizeof(s), true, 63864569856ULL, 30000000000ULL);  // cartao de 64 GB
    TEST_ASSERT_EQUAL_STRING("[OK]   MICROSD 64GB, 30GB LIVRES", s);
    sd_post_line(s, sizeof(s), true, 31914983424ULL, 0);  // 32 GB
    TEST_ASSERT_EQUAL_STRING("[OK]   MICROSD 32GB, 0MB LIVRES", s);
}
void test_ok_line_small_card_mb() {
    char s[48];
    sd_post_line(s, sizeof(s), true, 512000000ULL, 100000000ULL);
    TEST_ASSERT_EQUAL_STRING("[OK]   MICROSD 512MB, 100MB LIVRES", s);
}
// Falha: lembra que o cartao precisa ser FAT32 (exFAT nao e lido).
void test_fail_line_hint() {
    char s[48];
    sd_post_line(s, sizeof(s), false, 0, 0);
    TEST_ASSERT_EQUAL_STRING("[FAIL] MICROSD NAO LIDO (USE FAT32)", s);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_ok_line_gb);
    RUN_TEST(test_ok_line_small_card_mb);
    RUN_TEST(test_fail_line_hint);
    return UNITY_END();
}
