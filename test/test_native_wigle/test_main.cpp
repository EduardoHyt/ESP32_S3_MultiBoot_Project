#include <unity.h>
#include <string.h>
#include "wigle_writer.h"
#include "history_logic.h"
#include "map_logic.h"

void setUp() {}
void tearDown() {}

static const uint8_t MAC[6] = {0x3c, 0x84, 0x6a, 0x9f, 0x01, 0x7e};
static const char* T = "2026-12-05 14:32:07";

void test_auth() {
    TEST_ASSERT_EQUAL_STRING("[WPA2-PSK]", wigle_auth(3));
    TEST_ASSERT_EQUAL_STRING("[OPEN]", wigle_auth(0));
    TEST_ASSERT_EQUAL_STRING("[UNKNOWN]", wigle_auth(99));
}

void test_filename_e_hora() {
    char a[40], b[24];
    wigle_filename(a, sizeof(a), 2026, 12, 5, 14, 32, 7);
    wigle_time(b, sizeof(b), 2026, 12, 5, 14, 32, 7);
    TEST_ASSERT_EQUAL_STRING("/geo/wifi_20261205_143207.csv", a);
    TEST_ASSERT_EQUAL_STRING("2026-12-05 14:32:07", b);
}

void test_wigle_line_simples() {
    char l[160];
    size_t n = wigle_line(l, sizeof(l), MAC, "LabAudit_5G", 3, T, 6, -55, -23.5614, -46.6559, 812, 5);
    TEST_ASSERT_EQUAL_STRING(
        "3C:84:6A:9F:01:7E,LabAudit_5G,[WPA2-PSK],2026-12-05 14:32:07,6,-55,-23.561400,-46.655900,812.0,5.0,WIFI", l);
    TEST_ASSERT_EQUAL(strlen(l), n);
}

void test_wigle_line_virgula_aspas() {
    char l[160], f[48];
    wigle_line(l, sizeof(l), MAC, "Cafe, \"Bar\"", 0, T, 1, -70, -23.5, -46.6, 800, 5);
    TEST_ASSERT_NOT_NULL(strstr(l, ",\"Cafe, \"\"Bar\"\"\","));
    TEST_ASSERT_TRUE(csv_field(l, 1, f, sizeof(f)));
    TEST_ASSERT_EQUAL_STRING("Cafe, \"Bar\"", f);
}

void test_wigle_line_roundtrip_historico() {
    TEST_ASSERT_EQUAL(LogKind::Wigle, history_classify("/geo/wifi_x.csv", WIGLE_PRE_HEADER));
    HistCols c = history_default_cols(LogKind::Wigle);
    TEST_ASSERT_TRUE(history_cols_from_header(WIGLE_COL_HEADER, &c));
    char l[160];
    wigle_line(l, sizeof(l), MAC, "a,b", 3, T, 6, -55, -23.5614, -46.6559, 812, 5);
    double lat, lon;
    TEST_ASSERT_TRUE(history_point(c, l, &lat, &lon));
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, -23.5614, lat);
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, -46.6559, lon);
    char a[40], b[40], d[40];
    TEST_ASSERT_TRUE(map_popup_wigle(c, l, a, b, d, sizeof(a)));
    TEST_ASSERT_EQUAL_STRING("a,b", a);
    TEST_ASSERT_EQUAL_STRING("-55 dBm", b);
    TEST_ASSERT_EQUAL_STRING("3C:84:6A:9F:01:7E", d);
    wigle_line(l, sizeof(l), MAC, "", 3, T, 6, -60, -23.5, -46.6, 800, 5);
    TEST_ASSERT_TRUE(map_popup_wigle(c, l, a, b, d, sizeof(a)));
    TEST_ASSERT_EQUAL_STRING("(oculta)", a);
}

void test_live_upsert_nova_e_mais_forte() {
    LiveNet t[4];
    int n = 0;
    TEST_ASSERT_EQUAL(0, live_upsert(t, &n, 4, MAC, "x", -50, 6, 3, 100, 200));
    TEST_ASSERT_EQUAL(1, n);
    TEST_ASSERT_EQUAL(0, live_upsert(t, &n, 4, MAC, "x", -65, 11, 3, 900, 900));  // mais fraca
    TEST_ASSERT_EQUAL(1, n);
    TEST_ASSERT_EQUAL_INT32(100, t[0].x17);
    TEST_ASSERT_EQUAL(-50, t[0].rssi);
    TEST_ASSERT_EQUAL(11, t[0].ch);  // canal sempre atualiza
    live_upsert(t, &n, 4, MAC, "x", -40, 11, 3, 300, 400);  // mais forte
    TEST_ASSERT_EQUAL_INT32(300, t[0].x17);
    TEST_ASSERT_EQUAL_INT32(400, t[0].y17);
    TEST_ASSERT_EQUAL(-40, t[0].rssi);
}

void test_live_upsert_cheia() {
    LiveNet t[2];
    int n = 0;
    uint8_t m2[6] = {1, 2, 3, 4, 5, 6}, m3[6] = {9, 9, 9, 9, 9, 9};
    live_upsert(t, &n, 2, MAC, "a", -70, 1, 0, 1, 1);
    live_upsert(t, &n, 2, m2, "b", -70, 1, 0, 2, 2);
    TEST_ASSERT_EQUAL(-1, live_upsert(t, &n, 2, m3, "c", -30, 1, 0, 3, 3));
    TEST_ASSERT_EQUAL(2, n);
    TEST_ASSERT_EQUAL(1, live_upsert(t, &n, 2, m2, "b", -30, 1, 0, 7, 7));
    TEST_ASSERT_EQUAL_INT32(7, t[1].x17);
}

void test_live_upsert_diz_quando_vale_gravar() {
    LiveNet t[2];
    int n = 0;
    uint8_t m2[6] = {1, 2, 3, 4, 5, 6}, m3[6] = {9, 9, 9, 9, 9, 9};
    bool gravar = false;

    live_upsert(t, &n, 2, MAC, "x", -50, 6, 3, 100, 200, &gravar);
    TEST_ASSERT_TRUE(gravar);  // rede nova: sempre vai para o log

    live_upsert(t, &n, 2, MAC, "x", -65, 6, 3, 900, 900, &gravar);
    TEST_ASSERT_FALSE(gravar);  // mesma rede, sinal pior: nao repete no log

    live_upsert(t, &n, 2, MAC, "x", -50, 6, 3, 900, 900, &gravar);
    TEST_ASSERT_FALSE(gravar);  // sinal igual tambem nao

    live_upsert(t, &n, 2, MAC, "x", -40, 6, 3, 300, 400, &gravar);
    TEST_ASSERT_TRUE(gravar);  // mais forte: posicao melhor, vale gravar

    live_upsert(t, &n, 2, m2, "b", -70, 1, 0, 2, 2, &gravar);
    TEST_ASSERT_TRUE(gravar);
    TEST_ASSERT_EQUAL(-1, live_upsert(t, &n, 2, m3, "c", -30, 1, 0, 3, 3, &gravar));
    TEST_ASSERT_TRUE(gravar);  // tabela cheia: nao da para acompanhar, entao grava
}

void test_wigle_line_troca_controle() {
    char out[192];
    wigle_line(out, sizeof(out), MAC, "a\r\nb\x7F", 3, "2026-12-10 10:00:00", 6, -50, -23.5, -46.6, 700, 5);
    TEST_ASSERT_NOT_NULL(strstr(out, ",a??b?,"));
    TEST_ASSERT_NULL(strpbrk(out, "\r\n\x7F"));
}

void test_wigle_line_mantem_acento() {
    char out[192];
    wigle_line(out, sizeof(out), MAC, "Caf\xC3\xA9", 3, "2026-12-10 10:00:00", 6, -50, -23.5, -46.6, 700, 5);
    TEST_ASSERT_NOT_NULL(strstr(out, ",Caf\xC3\xA9,"));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_auth);
    RUN_TEST(test_filename_e_hora);
    RUN_TEST(test_wigle_line_simples);
    RUN_TEST(test_wigle_line_virgula_aspas);
    RUN_TEST(test_wigle_line_roundtrip_historico);
    RUN_TEST(test_live_upsert_nova_e_mais_forte);
    RUN_TEST(test_live_upsert_cheia);
    RUN_TEST(test_live_upsert_diz_quando_vale_gravar);
    RUN_TEST(test_wigle_line_troca_controle);
    RUN_TEST(test_wigle_line_mantem_acento);
    return UNITY_END();
}
