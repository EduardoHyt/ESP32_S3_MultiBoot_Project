#include <unity.h>
#include <string.h>
#include "ruview_logic.h"

void setUp() {}
void tearDown() {}

static const HistCols WIGLE14 = {6, 7, 11, 5};  // MAC,SSID,Auth,First,Chan,RSSI,Lat,Lon,Alt,Acc,Type

void test_parse_linha_valida() {
    RvNet n;
    TEST_ASSERT_TRUE(rv_parse(WIGLE14, "AA:BB:CC:DD:EE:01,Casa,[WPA2],2026-12-02 10:00:00,6,-67,-23.5,-46.6,700,5,WIFI", &n));
    TEST_ASSERT_EQUAL_STRING("AA:BB:CC:DD:EE:01", n.mac);
    TEST_ASSERT_EQUAL_STRING("Casa", n.ssid);
    TEST_ASSERT_EQUAL_INT(-67, n.rssi);
}
void test_parse_sem_posicao_ainda_vale() {
    RvNet n;  // sem fix (0,0): continua sendo uma rede proxima
    TEST_ASSERT_TRUE(rv_parse(WIGLE14, "AA:BB:CC:DD:EE:02,Cafe,[WPA2],t,1,-80,0,0,0,0,WIFI", &n));
}
void test_parse_rejeita_cabecalho_e_lixo() {
    RvNet n;
    TEST_ASSERT_FALSE(rv_parse(WIGLE14, "MAC,SSID,AuthMode,FirstSeen,Channel,RSSI,CurrentLatitude,CurrentLongitude,AltitudeMeters,AccuracyMeters,Type", &n));
    TEST_ASSERT_FALSE(rv_parse(WIGLE14, "WigleWifi-1.4,appRelease=1,model=x", &n));
    TEST_ASSERT_FALSE(rv_parse(WIGLE14, "", &n));
}
void test_parse_rejeita_rssi_invalido_ou_mac_vazio() {
    RvNet n;
    TEST_ASSERT_FALSE(rv_parse(WIGLE14, "AA:BB:CC:DD:EE:03,X,[WPA2],t,1,,0,0,0,0,WIFI", &n));
    TEST_ASSERT_FALSE(rv_parse(WIGLE14, "AA:BB:CC:DD:EE:03,X,[WPA2],t,1,+5,0,0,0,0,WIFI", &n));
    TEST_ASSERT_FALSE(rv_parse(WIGLE14, ",X,[WPA2],t,1,-60,0,0,0,0,WIFI", &n));
}
void test_parse_ssid_oculto_e_truncado() {
    RvNet n;
    TEST_ASSERT_TRUE(rv_parse(WIGLE14, "AA:BB:CC:DD:EE:04,,[WPA2],t,1,-60,0,0,0,0,WIFI", &n));
    TEST_ASSERT_EQUAL_STRING("", n.ssid);
    TEST_ASSERT_TRUE(rv_parse(WIGLE14, "AA:BB:CC:DD:EE:05,UmNomeDeRedeMuitoMuitoLongoMesmo,[WPA2],t,1,-60,0,0,0,0,WIFI", &n));
    TEST_ASSERT_EQUAL_INT((int)sizeof(n.ssid) - 1, (int)strlen(n.ssid));
}
void test_parse_ssid_com_virgula_sem_aspas() {
    RvNet n;
    HistCols w = history_default_cols(LogKind::Wigle);
    TEST_ASSERT_TRUE(rv_parse(w, "AA:BB:CC:DD:EE:07,Casa, Sala,[WPA2],2026-12-02 10:00:00,6,-40,-23.5,-46.6,700,5,WIFI", &n));
    TEST_ASSERT_EQUAL_STRING("Casa, Sala", n.ssid);
    TEST_ASSERT_EQUAL_INT(-40, n.rssi);
    TEST_ASSERT_EQUAL_STRING("AA:BB:CC:DD:EE:07", n.mac);
    // varias virgulas
    TEST_ASSERT_TRUE(rv_parse(w, "AA:BB:CC:DD:EE:08,a,b,c,[WPA2],t,6,-55,0,0,0,0,WIFI", &n));
    TEST_ASSERT_EQUAL_STRING("a,b,c", n.ssid);
    TEST_ASSERT_EQUAL_INT(-55, n.rssi);
    // campos a mais demais: rejeita
    TEST_ASSERT_FALSE(rv_parse(w, "AA:BB:CC:DD:EE:09,a,b,c,d,e,[WPA2],t,6,-55,0,0,0,0,WIFI", &n));
}
void test_parse_sem_coluna_rssi() {
    RvNet n;
    HistCols semRssi = {6, 7, 11, -1};
    TEST_ASSERT_FALSE(rv_parse(semRssi, "AA:BB:CC:DD:EE:06,X,[WPA2],t,1,-60,0,0,0,0,WIFI", &n));
}

static RvNet mk(const char* mac, int rssi) {
    RvNet n = {};
    strcpy(n.mac, mac);
    strcpy(n.ssid, "s");
    n.rssi = rssi;
    return n;
}
void test_add_dedupe_mantem_o_mais_forte() {
    RvTable t;
    rv_add(t, mk("A", -80));
    rv_add(t, mk("A", -60));
    rv_add(t, mk("A", -90));
    TEST_ASSERT_EQUAL_INT(1, t.count);
    TEST_ASSERT_EQUAL_INT(-60, t.net[0].rssi);
}
void test_add_cheia_troca_a_mais_fraca() {
    RvTable t;
    for (int i = 0; i < RV_MAX; i++) {
        char m[8];
        snprintf(m, sizeof(m), "M%d", i);
        rv_add(t, mk(m, -50 - i));  // -50 .. -57
    }
    TEST_ASSERT_EQUAL_INT(RV_MAX, t.count);
    rv_add(t, mk("FRACA", -90));    // mais fraca que todas: nao entra
    for (int i = 0; i < t.count; i++) TEST_ASSERT_NOT_EQUAL(0, strcmp(t.net[i].mac, "FRACA"));
    rv_add(t, mk("FORTE", -40));    // entra no lugar da mais fraca (-57)
    bool forte = false, fraca57 = false;
    for (int i = 0; i < t.count; i++) {
        if (!strcmp(t.net[i].mac, "FORTE")) forte = true;
        if (t.net[i].rssi == -57) fraca57 = true;
    }
    TEST_ASSERT_TRUE(forte);
    TEST_ASSERT_FALSE(fraca57);
    TEST_ASSERT_EQUAL_INT(RV_MAX, t.count);
}
void test_sort_do_mais_forte_ao_mais_fraco() {
    RvTable t;
    rv_add(t, mk("A", -80));
    rv_add(t, mk("B", -50));
    rv_add(t, mk("C", -65));
    rv_sort(t);
    TEST_ASSERT_EQUAL_INT(-50, t.net[0].rssi);
    TEST_ASSERT_EQUAL_INT(-65, t.net[1].rssi);
    TEST_ASSERT_EQUAL_INT(-80, t.net[2].rssi);
}

void test_tail_start() {
    TEST_ASSERT_EQUAL_UINT32(0, rv_tail_start(1000));
    TEST_ASSERT_EQUAL_UINT32(0, rv_tail_start(RV_TAIL_BYTES));
    TEST_ASSERT_EQUAL_UINT32(10, rv_tail_start(RV_TAIL_BYTES + 10));
}

void test_distance_text() {
    char s[12];
    rv_distance_text(s, sizeof(s), -59);   // 1 m
    TEST_ASSERT_EQUAL_STRING("1.0M", s);
    rv_distance_text(s, sizeof(s), -79);   // 10 m
    TEST_ASSERT_EQUAL_STRING("10M", s);
    rv_distance_text(s, sizeof(s), -110);  // muito longe
    TEST_ASSERT_EQUAL_STRING(">99M", s);
}

void test_bar_len_mais_perto_mais_longa() {
    TEST_ASSERT_EQUAL_INT(48, rv_bar_len(-30, 48));   // limite forte
    TEST_ASSERT_EQUAL_INT(0, rv_bar_len(-95, 48));    // limite fraco
    TEST_ASSERT_TRUE(rv_bar_len(-50, 48) > rv_bar_len(-70, 48));
    TEST_ASSERT_EQUAL_INT(48, rv_bar_len(-10, 48));   // acima do limite: trava
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_parse_linha_valida);
    RUN_TEST(test_parse_sem_posicao_ainda_vale);
    RUN_TEST(test_parse_rejeita_cabecalho_e_lixo);
    RUN_TEST(test_parse_rejeita_rssi_invalido_ou_mac_vazio);
    RUN_TEST(test_parse_ssid_oculto_e_truncado);
    RUN_TEST(test_parse_ssid_com_virgula_sem_aspas);
    RUN_TEST(test_parse_sem_coluna_rssi);
    RUN_TEST(test_add_dedupe_mantem_o_mais_forte);
    RUN_TEST(test_add_cheia_troca_a_mais_fraca);
    RUN_TEST(test_sort_do_mais_forte_ao_mais_fraco);
    RUN_TEST(test_tail_start);
    RUN_TEST(test_distance_text);
    RUN_TEST(test_bar_len_mais_perto_mais_longa);
    return UNITY_END();
}
