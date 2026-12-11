#include <unity.h>
#include "history_logic.h"

void setUp() {}
void tearDown() {}

static const char* WIGLE_HDR = "WigleWifi-1.4,appRelease=1.0,model=Marauder";

void test_classify_geo_track() {
    TEST_ASSERT_TRUE(history_classify("20261130_143205.csv", "utc,lat,lon,alt_m,sats,hdop") == LogKind::GeoTrack);
}
void test_classify_wigle_by_header() {
    TEST_ASSERT_TRUE(history_classify("scan.csv", WIGLE_HDR) == LogKind::Wigle);
}
void test_classify_wigle_by_name() {
    TEST_ASSERT_TRUE(history_classify("wardrive_3.log", "MAC,SSID,AuthMode") == LogKind::Wigle);
    TEST_ASSERT_TRUE(history_classify("/marauder/WARDRIVE_0.LOG", "") == LogKind::Wigle);
}
void test_classify_other_files() {
    TEST_ASSERT_TRUE(history_classify("capture.pcap", WIGLE_HDR) == LogKind::None);
    TEST_ASSERT_TRUE(history_classify("notas.csv", "a,b,c") == LogKind::None);
    TEST_ASSERT_TRUE(history_classify("wardrive", "") == LogKind::None);
}
void test_classify_ignores_ghost_csv() {
    TEST_ASSERT_TRUE(history_classify("/geo/ghost_scan_01.csv", WIGLE_HDR) == LogKind::None);
    TEST_ASSERT_TRUE(history_classify("GHOST_wardrive.CSV", WIGLE_HDR) == LogKind::None);
}

void test_csv_field_plain() {
    char f[32];
    TEST_ASSERT_TRUE(csv_field("a,bb,ccc", 1, f, sizeof(f)));
    TEST_ASSERT_EQUAL_STRING("bb", f);
    TEST_ASSERT_TRUE(csv_field("a,bb,ccc", 2, f, sizeof(f)));
    TEST_ASSERT_EQUAL_STRING("ccc", f);
    TEST_ASSERT_FALSE(csv_field("a,bb,ccc", 3, f, sizeof(f)));
}
void test_csv_field_quoted_comma_and_quote() {
    char f[32];
    const char* line = "AA:BB,\"Cafe, \"\"Wifi\"\"\",WPA2,x";
    TEST_ASSERT_TRUE(csv_field(line, 1, f, sizeof(f)));
    TEST_ASSERT_EQUAL_STRING("Cafe, \"Wifi\"", f);
    TEST_ASSERT_TRUE(csv_field(line, 2, f, sizeof(f)));
    TEST_ASSERT_EQUAL_STRING("WPA2", f);
}
void test_csv_field_strips_line_end() {
    char f[32];
    TEST_ASSERT_TRUE(csv_field("1,2,3\r\n", 2, f, sizeof(f)));
    TEST_ASSERT_EQUAL_STRING("3", f);
}

void test_point_geo_track() {
    double lat = 0, lon = 0;
    TEST_ASSERT_TRUE(history_point(history_default_cols(LogKind::GeoTrack), "14:32:05,-23.550520,-46.633308,760.0,8,1.2", &lat, &lon));
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, -23.55052, lat);
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, -46.633308, lon);
}
void test_point_wigle_with_quoted_ssid() {
    double lat = 0, lon = 0;
    const char* line = "AA:BB:CC:DD:EE:FF,\"Bar, do Ze\",[WPA2],2026-11-30 14:00:00,6,-70,-23.5,-46.6,760,5,WIFI";
    TEST_ASSERT_TRUE(history_point(history_default_cols(LogKind::Wigle), line, &lat, &lon));
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, -23.5, lat);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, -46.6, lon);
}
void test_point_rejects_header_cut_and_zero() {
    double lat = 0, lon = 0;
    TEST_ASSERT_FALSE(history_point(history_default_cols(LogKind::GeoTrack), "utc,lat,lon,alt_m,sats,hdop", &lat, &lon));
    TEST_ASSERT_FALSE(history_point(history_default_cols(LogKind::GeoTrack), "14:32:05,-23.55", &lat, &lon));     // linha cortada
    TEST_ASSERT_FALSE(history_point(history_default_cols(LogKind::GeoTrack), "14:32:05,-23.5x,-46.6", &lat, &lon)); // lixo
    TEST_ASSERT_FALSE(history_point(history_default_cols(LogKind::Wigle), "M,S,A,F,6,-70,0.000000,0.000000,0,0,WIFI", &lat, &lon));
    TEST_ASSERT_FALSE(history_point(history_default_cols(LogKind::GeoTrack), "14:32:05,95.0,10.0,1,1,1", &lat, &lon)); // fora do mundo
    TEST_ASSERT_FALSE(history_point(history_default_cols(LogKind::None), "14:32:05,-23.5,-46.6", &lat, &lon));
}

// Revisao final: achados 1-3
void test_point_accepts_unquoted_comma_in_ssid() {
    // SSID "Bar,Ze" sem aspas (Marauder): um campo a mais; lat/lon sao lidos deslocados.
    double lat = 0, lon = 0;
    const char* line = "AA:BB:CC:DD:EE:FF,Bar,Ze,[WPA2],2026-11-30 14:00:00,6,-70,-23.5,-46.6,760,5,WIFI";
    TEST_ASSERT_TRUE(history_point(history_default_cols(LogKind::Wigle), line, &lat, &lon));
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, -23.5, lat);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, -46.6, lon);
}
void test_point_rejects_too_many_extra_fields_and_geotrack() {
    double lat = 0, lon = 0;
    TEST_ASSERT_FALSE(history_point(history_default_cols(LogKind::Wigle),
        "AA:BB,a,b,c,d,e,[WPA2],2026-11-30 14:00:00,6,-70,-23.5,-46.6,760,5,WIFI", &lat, &lon));  // 4 virgulas a mais
    TEST_ASSERT_FALSE(history_point(history_default_cols(LogKind::GeoTrack),
        "14:32:05,-23.550520,-46.633308,760.0,8,1.2,extra", &lat, &lon));  // trajeto: exige o numero exato
}
void test_extra_and_col() {
    HistCols w = history_default_cols(LogKind::Wigle);
    TEST_ASSERT_EQUAL_INT(0, history_extra(w, "A,B,C,D,E,-70,1,2,3,4,WIFI"));
    TEST_ASSERT_EQUAL_INT(1, history_extra(w, "A,B,B2,C,D,E,-70,1,2,3,4,WIFI"));
    TEST_ASSERT_EQUAL_INT(-1, history_extra(w, "A,B,C"));
    TEST_ASSERT_EQUAL_INT(0, history_col(0, 2));
    TEST_ASSERT_EQUAL_INT(1, history_col(1, 2));
    TEST_ASSERT_EQUAL_INT(8, history_col(6, 2));
}
void test_point_rejects_line_cut_in_longitude() {
    double lat = 0, lon = 0;
    TEST_ASSERT_FALSE(history_point(history_default_cols(LogKind::GeoTrack), "14:32:05,-23.550520,-46.6", &lat, &lon));
    TEST_ASSERT_FALSE(history_point(history_default_cols(LogKind::Wigle),
                                    "AA:BB:CC:DD:EE:FF,X,[WPA2],2026-11-30 14:00:00,6,-70,-23.5,-4", &lat, &lon));
}
void test_point_rejects_extra_comma_outside_ssid() {
    // Campo a mais vindo de DEPOIS da lon (nao de virgula no SSID): deslocar as colunas as
    // cegas leria lat/lon do lugar errado e plotaria um ponto plausivel porem ERRADO.
    // A coluna de RSSI deslocada ("-23.5") nao parece um RSSI -> a linha e descartada.
    double lat = 0, lon = 0;
    const char* line =
        "AA:BB:CC:DD:EE:FF,MyWifi,[WPA2],2026-11-30 14:00:00,6,-70,-23.5,-46.6,-10.0,760,5,WIFI";
    TEST_ASSERT_FALSE(history_point(history_default_cols(LogKind::Wigle), line, &lat, &lon));
}
static const char* WIGLE16_COLS =
    "MAC,SSID,AuthMode,FirstSeen,Channel,Frequency,RSSI,CurrentLatitude,CurrentLongitude,"
    "AltitudeMeters,AccuracyMeters,RCOIs,MfgrId,Type";
void test_cols_from_wigle16_header() {
    HistCols c = history_default_cols(LogKind::Wigle);
    TEST_ASSERT_TRUE(history_cols_from_header(WIGLE16_COLS, &c));
    TEST_ASSERT_EQUAL_INT(7, c.lat);
    TEST_ASSERT_EQUAL_INT(8, c.lon);
    TEST_ASSERT_EQUAL_INT(14, c.count);
    TEST_ASSERT_EQUAL_INT(6, c.rssi);                  // RSSI no WiGLE 1.6 e a coluna 6
    double lat = 0, lon = 0;
    const char* line = "AA:BB:CC:DD:EE:FF,X,[WPA2],2026-11-30 14:00:00,6,2437,-70,-23.5,-46.6,760,5,,,WIFI";
    TEST_ASSERT_TRUE(history_point(c, line, &lat, &lon));
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, -23.5, lat);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, -46.6, lon);
}
void test_cols_header_without_position_keeps_default() {
    HistCols c = history_default_cols(LogKind::Wigle);
    TEST_ASSERT_FALSE(history_cols_from_header("MAC,SSID,AuthMode", &c));
    TEST_ASSERT_EQUAL_INT(6, c.lat);
    TEST_ASSERT_EQUAL_INT(7, c.lon);
    TEST_ASSERT_EQUAL_INT(11, c.count);
}

void test_box_corners() {
    GeoBox b;
    box_add(b, 0.0, 0.0);
    box_add(b, 1.0, 1.0);
    int16_t px, py;
    // retangulo quadrado: lat cresce para cima (y menor), lon para a direita
    TEST_ASSERT_TRUE(box_to_screen(b, 1.0, 0.0, 10, 20, 100, 100, &px, &py));
    TEST_ASSERT_EQUAL_INT16(10, px);
    TEST_ASSERT_EQUAL_INT16(20, py);
    TEST_ASSERT_TRUE(box_to_screen(b, 0.0, 1.0, 10, 20, 100, 100, &px, &py));
    TEST_ASSERT_EQUAL_INT16(109, px);
    TEST_ASSERT_EQUAL_INT16(119, py);
}
void test_box_single_point_is_centered() {
    GeoBox b;
    box_add(b, -23.5, -46.6);
    int16_t px, py;
    TEST_ASSERT_TRUE(box_to_screen(b, -23.5, -46.6, 0, 0, 101, 51, &px, &py));
    TEST_ASSERT_EQUAL_INT16(50, px);
    TEST_ASSERT_EQUAL_INT16(25, py);
}
void test_box_keeps_aspect() {
    GeoBox b;               // 2 graus de lon por 1 de lat no equador: largura manda
    box_add(b, 0.0, 0.0);
    box_add(b, 1.0, 2.0);
    int16_t px, py;
    TEST_ASSERT_TRUE(box_to_screen(b, 1.0, 2.0, 0, 0, 201, 201, &px, &py));
    TEST_ASSERT_EQUAL_INT16(200, px);
    TEST_ASSERT_EQUAL_INT16(50, py);   // altura usada = 100, centrada em 201
}
void test_box_empty_rejects() {
    GeoBox b;
    int16_t px, py;
    TEST_ASSERT_FALSE(box_to_screen(b, 0, 0, 0, 0, 100, 100, &px, &py));
}

void test_order_geo_newest_first() {
    TEST_ASSERT_TRUE(history_before("/geo/20261201_080000.csv", LogKind::GeoTrack, "/geo/20261130_143205.csv", LogKind::GeoTrack));
    TEST_ASSERT_FALSE(history_before("/geo/20261130_143205.csv", LogKind::GeoTrack, "/geo/20261201_080000.csv", LogKind::GeoTrack));
}
void test_order_geo_before_wigle() {
    TEST_ASSERT_TRUE(history_before("/geo/20261130_143205.csv", LogKind::GeoTrack, "/wardrive_9.log", LogKind::Wigle));
    TEST_ASSERT_FALSE(history_before("/wardrive_9.log", LogKind::Wigle, "/geo/20261130_143205.csv", LogKind::GeoTrack));
}
void test_order_wigle_numeric() {
    TEST_ASSERT_TRUE(history_before("/wardrive_10.log", LogKind::Wigle, "/wardrive_9.log", LogKind::Wigle));
    TEST_ASSERT_FALSE(history_before("/wardrive_9.log", LogKind::Wigle, "/wardrive_10.log", LogKind::Wigle));
}

struct SlotEntry { char path[72]; LogKind kind; };

void test_slot_com_vaga() {
    SlotEntry l[2] = {{"/geo/20261201_100000.csv", LogKind::GeoTrack}};
    TEST_ASSERT_EQUAL(1, history_slot(l, 1, 2, "/geo/20261202_100000.csv", LogKind::GeoTrack));
}

void test_slot_cheia_sai_o_mais_antigo() {
    SlotEntry l[2] = {{"/geo/20261202_100000.csv", LogKind::GeoTrack},
                      {"/geo/20261201_100000.csv", LogKind::GeoTrack}};
    TEST_ASSERT_EQUAL(1, history_slot(l, 2, 2, "/geo/20261203_100000.csv", LogKind::GeoTrack));
    TEST_ASSERT_EQUAL(-1, history_slot(l, 2, 2, "/geo/20261130_100000.csv", LogKind::GeoTrack));
}

void test_slot_trajetos_nao_expulsam_wigle() {
    SlotEntry l[3] = {{"/wardrive_1.log", LogKind::Wigle},
                      {"/geo/20261201_100000.csv", LogKind::GeoTrack},
                      {"/geo/20261202_100000.csv", LogKind::GeoTrack}};
    TEST_ASSERT_EQUAL(1, history_slot(l, 3, 3, "/geo/20261203_100000.csv", LogKind::GeoTrack));
}

void test_slot_wigle_entra_no_lugar_de_trajeto() {
    SlotEntry l[2] = {{"/geo/20261202_100000.csv", LogKind::GeoTrack},
                      {"/geo/20261201_100000.csv", LogKind::GeoTrack}};
    TEST_ASSERT_EQUAL(1, history_slot(l, 2, 2, "/wardrive_1.log", LogKind::Wigle));
}

void test_slot_empate_sai_do_tipo_novo() {
    SlotEntry l[3] = {{"/geo/20261201_100000.csv", LogKind::GeoTrack},
                      {"/geo/20261202_100000.csv", LogKind::GeoTrack},
                      {"/wardrive_1.log", LogKind::Wigle}};
    TEST_ASSERT_EQUAL(2, history_slot(l, 3, 3, "/wardrive_2.log", LogKind::Wigle));
    TEST_ASSERT_EQUAL(-1, history_slot(l, 0, 0, "/wardrive_2.log", LogKind::Wigle));
}

void test_wigle_date() {
    char d[20];
    HistCols c = history_default_cols(LogKind::Wigle);
    TEST_ASSERT_TRUE(wigle_date(c, "AA:BB:CC:DD:EE:FF,Casa,[WPA2],2026-12-10 21:00:05,6,-60,-23.5,-46.6,0,5,WIFI", d));
    TEST_ASSERT_EQUAL_STRING("2026-12-10 21:00:05", d);
    TEST_ASSERT_TRUE(wigle_date(c, "AA:BB:CC:DD:EE:FF,Casa, 2,[WPA2],2026-12-10 21:00:05,6,-60,-23.5,-46.6,0,5,WIFI", d));
    TEST_ASSERT_EQUAL_STRING("2026-12-10 21:00:05", d);
    TEST_ASSERT_FALSE(wigle_date(c, "AA:BB:CC:DD:EE:FF,Casa,[WPA2],,6,-60,-23.5,-46.6,0,5,WIFI", d));
    TEST_ASSERT_FALSE(wigle_date(c, "AA:BB:CC:DD:EE:FF,Casa,[WPA2],1970-01-01 00:00:00,6,-60,-23.5,-46.6,0,5,WIFI", d));
    TEST_ASSERT_FALSE(wigle_date(c, "MAC,SSID,AuthMode,FirstSeen,Channel,RSSI,CurrentLatitude,CurrentLongitude,AltitudeMeters,AccuracyMeters,Type", d));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_classify_geo_track);
    RUN_TEST(test_classify_wigle_by_header);
    RUN_TEST(test_classify_wigle_by_name);
    RUN_TEST(test_classify_other_files);
    RUN_TEST(test_classify_ignores_ghost_csv);
    RUN_TEST(test_csv_field_plain);
    RUN_TEST(test_csv_field_quoted_comma_and_quote);
    RUN_TEST(test_csv_field_strips_line_end);
    RUN_TEST(test_point_geo_track);
    RUN_TEST(test_point_wigle_with_quoted_ssid);
    RUN_TEST(test_point_rejects_header_cut_and_zero);
    RUN_TEST(test_box_corners);
    RUN_TEST(test_box_single_point_is_centered);
    RUN_TEST(test_box_keeps_aspect);
    RUN_TEST(test_box_empty_rejects);
    RUN_TEST(test_order_geo_newest_first);
    RUN_TEST(test_order_geo_before_wigle);
    RUN_TEST(test_order_wigle_numeric);
    RUN_TEST(test_point_accepts_unquoted_comma_in_ssid);
    RUN_TEST(test_point_rejects_too_many_extra_fields_and_geotrack);
    RUN_TEST(test_extra_and_col);
    RUN_TEST(test_point_rejects_line_cut_in_longitude);
    RUN_TEST(test_point_rejects_extra_comma_outside_ssid);
    RUN_TEST(test_cols_from_wigle16_header);
    RUN_TEST(test_cols_header_without_position_keeps_default);
    RUN_TEST(test_slot_com_vaga);
    RUN_TEST(test_slot_cheia_sai_o_mais_antigo);
    RUN_TEST(test_slot_trajetos_nao_expulsam_wigle);
    RUN_TEST(test_slot_wigle_entra_no_lugar_de_trajeto);
    RUN_TEST(test_slot_empate_sai_do_tipo_novo);
    RUN_TEST(test_wigle_date);
    return UNITY_END();
}
