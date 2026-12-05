#include <unity.h>
#include <string.h>
#include <string>
#include "map_logic.h"
#include "line_reader.h"

void setUp() {}
void tearDown() {}

// ---------- Projecao e vista (valores do gerador do PC, tools/mapa/tiles.py) ----------

void test_px17_masp() {
    int32_t x, y;
    map_px17(-46.6559, -23.5614, &x, &y);
    TEST_ASSERT_EQUAL_INT32(12428570, x);
    TEST_ASSERT_EQUAL_INT32(19037944, y);
}

static void assert_blit(const TileBlit& b, int32_t tx, int32_t ty, int sx, int sy, int dx, int dy, int w, int h) {
    TEST_ASSERT_EQUAL_INT32(tx, b.tx); TEST_ASSERT_EQUAL_INT32(ty, b.ty);
    TEST_ASSERT_EQUAL(sx, b.sx); TEST_ASSERT_EQUAL(sy, b.sy);
    TEST_ASSERT_EQUAL(dx, b.dx); TEST_ASSERT_EQUAL(dy, b.dy);
    TEST_ASSERT_EQUAL(w, b.w); TEST_ASSERT_EQUAL(h, b.h);
}

void test_blits_masp_z17() {
    MapView v{12428570, 19037944, 17};
    TileBlit b[6];
    TEST_ASSERT_EQUAL(4, map_blits(v, 320, 240, b, 6));
    assert_blit(b[0], 48548, 74366, 122, 128, 0, 0, 134, 128);
    assert_blit(b[1], 48549, 74366, 0, 128, 134, 0, 186, 128);
    assert_blit(b[2], 48548, 74367, 122, 0, 0, 128, 134, 112);
    assert_blit(b[3], 48549, 74367, 0, 0, 134, 128, 186, 112);
}

void test_blits_z12_usa_shift() {
    MapView v{12428570, 19037944, 12};
    int32_t x0, y0;
    map_origin(v, 320, 240, &x0, &y0);
    TEST_ASSERT_EQUAL_INT32(388392 - 160, x0);
    TEST_ASSERT_EQUAL_INT32(594935 - 120, y0);
    TileBlit b[6];
    TEST_ASSERT_TRUE(map_blits(v, 320, 240, b, 6) > 0);
    TEST_ASSERT_EQUAL_INT32(1516, b[0].tx);
}

// Origem negativa (-60, -20): 3 colunas x 2 linhas; o 1o recorte tem tx = ty = -1 (o arquivo
// nao existe e vira preto), sem conta errada.
void test_blits_canto_negativo() {
    MapView v{100, 100, 17};
    TileBlit b[8];
    int n = map_blits(v, 320, 240, b, 8);
    TEST_ASSERT_EQUAL(6, n);
    assert_blit(b[0], -1, -1, 196, 236, 0, 0, 60, 20);
    int area = 0;
    for (int i = 0; i < n; i++) area += b[i].w * b[i].h;
    TEST_ASSERT_EQUAL(320 * 240, area);
}

void test_zoom_limites() {
    MapView v{1000, 2000, 17};
    map_zoom(v, +1);
    TEST_ASSERT_EQUAL(17, v.z);
    v.z = 12;
    map_zoom(v, -1);
    TEST_ASSERT_EQUAL(12, v.z);
    v.z = 16;
    map_zoom(v, -1);
    TEST_ASSERT_EQUAL(15, v.z);
    TEST_ASSERT_EQUAL_INT32(1000, v.cx17);
    TEST_ASSERT_EQUAL_INT32(2000, v.cy17);
}

void test_pan_escala() {
    MapView v{1000, 2000, 17};
    map_pan(v, 10, 0);
    TEST_ASSERT_EQUAL_INT32(990, v.cx17);
    MapView w{1000, 2000, 15};
    map_pan(w, 10, -4);
    TEST_ASSERT_EQUAL_INT32(960, w.cx17);
    TEST_ASSERT_EQUAL_INT32(2016, w.cy17);
}

void test_to_screen_centro() {
    MapView v{12428570, 19037944, 17};
    int16_t sx, sy;
    TEST_ASSERT_TRUE(map_to_screen(v, 12428570, 19037944, 320, 240, &sx, &sy));
    TEST_ASSERT_EQUAL(160, sx);
    TEST_ASSERT_EQUAL(120, sy);
    TEST_ASSERT_FALSE(map_to_screen(v, 12428570 + 1000, 19037944, 320, 240, &sx, &sy));
}

// ---------- Ajuste inicial ----------

static void box17(double lon0, double lat0, double lon1, double lat1, int32_t* x0, int32_t* y0, int32_t* x1, int32_t* y1) {
    map_px17(lon0, lat1, x0, y0);  // canto superior esquerdo
    map_px17(lon1, lat0, x1, y1);
}

void test_fit_bairro() {
    int32_t x0, y0, x1, y1;
    box17(-46.672, -23.578, -46.635, -23.552, &x0, &y0, &x1, &y1);
    TEST_ASSERT_EQUAL(13, map_fit(x0, y0, x1, y1, MAP_FIT_W, MAP_FIT_H));
}
void test_fit_ponto_unico() {
    TEST_ASSERT_EQUAL(17, map_fit(500, 500, 500, 500, MAP_FIT_W, MAP_FIT_H));
}
void test_fit_sem_pontos() {
    TEST_ASSERT_EQUAL(12, map_fit(1000, 1000, 0, 0, MAP_FIT_W, MAP_FIT_H));
}
void test_fit_grande_sp() {
    int32_t x0, y0, x1, y1;
    box17(-47.21, -24.06, -46.18, -23.18, &x0, &y0, &x1, &y1);
    TEST_ASSERT_EQUAL(12, map_fit(x0, y0, x1, y1, MAP_FIT_W, MAP_FIT_H));
}

// ---------- Toque e arquivo ----------

void test_nearest() {
    int16_t xs[] = {10, 100, 105}, ys[] = {10, 100, 103};
    TEST_ASSERT_EQUAL(2, map_nearest(xs, ys, 3, 103, 101, 10));
    TEST_ASSERT_EQUAL(-1, map_nearest(xs, ys, 3, 200, 200, 10));
    TEST_ASSERT_EQUAL(-1, map_nearest(xs, ys, 0, 10, 10, 10));
}

void test_tile_path() {
    char p[40];
    map_tile_path(p, sizeof(p), 17, 48549, 74366);
    TEST_ASSERT_EQUAL_STRING("/mapa/17/48549/74366.565", p);
}

static const char* WIGLE_HDR =
    "MAC,SSID,AuthMode,FirstSeen,Channel,RSSI,CurrentLatitude,CurrentLongitude,AltitudeMeters,AccuracyMeters,Type";

void test_popup_wigle() {
    HistCols c = history_default_cols(LogKind::Wigle);
    TEST_ASSERT_TRUE(history_cols_from_header(WIGLE_HDR, &c));
    char a[32], b[32], d[32];
    TEST_ASSERT_TRUE(map_popup_wigle(c, "3C:84:6A:9F:01:7E,LabAudit_5G,[WPA2],2026-12-01 10:00:00,6,-55,-23.5614,-46.6559,800,5,WIFI",
                                     a, b, d, sizeof(a)));
    TEST_ASSERT_EQUAL_STRING("LabAudit_5G", a);
    TEST_ASSERT_EQUAL_STRING("-55 dBm", b);
    TEST_ASSERT_EQUAL_STRING("3C:84:6A:9F:01:7E", d);
}
void test_popup_wigle_ssid_virgula() {
    HistCols c = history_default_cols(LogKind::Wigle);
    TEST_ASSERT_TRUE(history_cols_from_header(WIGLE_HDR, &c));
    char a[32], b[32], d[32];
    TEST_ASSERT_TRUE(map_popup_wigle(c, "E4:F0:42:77:88:99,Cafe, Bar,[OPEN],2026-12-01 10:00:00,1,-71,-23.5,-46.6,800,5,WIFI",
                                     a, b, d, sizeof(a)));
    TEST_ASSERT_EQUAL_STRING("Cafe, Bar", a);
    TEST_ASSERT_EQUAL_STRING("-71 dBm", b);
    TEST_ASSERT_EQUAL_STRING("E4:F0:42:77:88:99", d);
}
void test_popup_wigle_oculta() {
    HistCols c = history_default_cols(LogKind::Wigle);
    char a[32], b[32], d[32];
    TEST_ASSERT_TRUE(map_popup_wigle(c, "F0:9F:C2:44:10:AA,,[WPA2],2026-12-01 10:00:00,11,-58,-23.5,-46.6,800,5,WIFI",
                                     a, b, d, sizeof(a)));
    TEST_ASSERT_EQUAL_STRING("(oculta)", a);
    TEST_ASSERT_EQUAL_STRING("-58 dBm", b);
}
void test_popup_geo() {
    char a[32], b[32];
    TEST_ASSERT_TRUE(map_popup_geo("14:32:07,-23.561400,-46.655900,812.0,9,0.9", a, b, sizeof(a)));
    TEST_ASSERT_EQUAL_STRING("14:32:07", a);
    TEST_ASSERT_EQUAL_STRING("-23.56140 -46.65590", b);
}

// ---------- Leitor de linhas com posicao ----------

struct FakeFile {
    std::string data;
    size_t pos = 0;
    int read(uint8_t* buf, size_t n) {
        size_t k = data.size() - pos < n ? data.size() - pos : n;
        memcpy(buf, data.data() + pos, k);
        pos += k;
        return (int)k;
    }
};

void test_lineReader_offsets() {
    FakeFile f{"ab\ncd\r\nefg"};
    LineReaderT<FakeFile> r(f);
    char out[16];
    TEST_ASSERT_TRUE(r.next(out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("ab", out);
    TEST_ASSERT_EQUAL_UINT32(0, r.lineStart);
    TEST_ASSERT_TRUE(r.next(out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("cd", out);
    TEST_ASSERT_EQUAL_UINT32(3, r.lineStart);
    TEST_ASSERT_TRUE(r.next(out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("efg", out);
    TEST_ASSERT_EQUAL_UINT32(7, r.lineStart);
    TEST_ASSERT_FALSE(r.next(out, sizeof(out)));
}

void test_lineReader_offsets_longo() {
    std::string linha(600, 'x');
    FakeFile f{linha + "\n" + linha + "\n" + linha + "\n"};
    LineReaderT<FakeFile> r(f);
    char out[64];
    uint32_t esperado[] = {0, 601, 1202};
    for (uint32_t e : esperado) {
        TEST_ASSERT_TRUE(r.next(out, sizeof(out)));
        TEST_ASSERT_EQUAL_UINT32(e, r.lineStart);
        TEST_ASSERT_EQUAL(63, (int)strlen(out));  // cortada no buffer de saida
    }
    TEST_ASSERT_FALSE(r.next(out, sizeof(out)));
}

void test_lineReader_start() {
    FakeFile f{"linha\noutra\n"};
    LineReaderT<FakeFile> r(f, 1000);  // como depois de um seek(1000)
    char out[16];
    TEST_ASSERT_TRUE(r.next(out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT32(1000, r.lineStart);
    TEST_ASSERT_TRUE(r.next(out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT32(1006, r.lineStart);
}

// ---------- Ao vivo: raio, seta e trajeto ----------

void test_radius_px() {
    TEST_ASSERT_INT32_WITHIN(1, 2740, map_radius_px17(-23.55, 3000));
    TEST_ASSERT_INT32_WITHIN(1, 1370, map_radius_px17(-23.55, 1500));
}

static void assert_tip(double course, int x, int y) {
    int16_t xs[3], ys[3];
    map_arrow(100, 100, course, 20, xs, ys);
    TEST_ASSERT_EQUAL(x, xs[0]);
    TEST_ASSERT_EQUAL(y, ys[0]);
}
void test_arrow_ponta() {
    assert_tip(0, 100, 80);
    assert_tip(90, 120, 100);
    assert_tip(180, 100, 120);
    assert_tip(45, 114, 86);
}
void test_arrow_base_simetrica() {
    int16_t xs[3], ys[3];
    map_arrow(100, 100, 0, 20, xs, ys);
    TEST_ASSERT_EQUAL(200, xs[1] + xs[2]);
    TEST_ASSERT_EQUAL(ys[1], ys[2]);
    TEST_ASSERT_TRUE(ys[1] > 100);
}

void test_trail_ordem() {
    int32_t buf[10];
    MapTrail t; t.xy = buf; t.cap = 5;
    for (int i = 1; i <= 3; i++) t.push(i, i);
    TEST_ASSERT_EQUAL(3, t.n);
    int32_t x, y;
    t.get(0, &x, &y); TEST_ASSERT_EQUAL_INT32(1, x); TEST_ASSERT_EQUAL_INT32(1, y);
    t.get(2, &x, &y); TEST_ASSERT_EQUAL_INT32(3, x);
}
void test_trail_cheio() {
    int32_t buf[6];
    MapTrail t; t.xy = buf; t.cap = 3;
    for (int i = 1; i <= 5; i++) t.push(i, i);
    TEST_ASSERT_EQUAL(3, t.n);
    int32_t x, y;
    t.get(0, &x, &y); TEST_ASSERT_EQUAL_INT32(3, x);
    t.get(2, &x, &y); TEST_ASSERT_EQUAL_INT32(5, x); TEST_ASSERT_EQUAL_INT32(5, y);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_px17_masp);
    RUN_TEST(test_blits_masp_z17);
    RUN_TEST(test_blits_z12_usa_shift);
    RUN_TEST(test_blits_canto_negativo);
    RUN_TEST(test_zoom_limites);
    RUN_TEST(test_pan_escala);
    RUN_TEST(test_to_screen_centro);
    RUN_TEST(test_fit_bairro);
    RUN_TEST(test_fit_ponto_unico);
    RUN_TEST(test_fit_sem_pontos);
    RUN_TEST(test_fit_grande_sp);
    RUN_TEST(test_nearest);
    RUN_TEST(test_tile_path);
    RUN_TEST(test_popup_wigle);
    RUN_TEST(test_popup_wigle_ssid_virgula);
    RUN_TEST(test_popup_wigle_oculta);
    RUN_TEST(test_popup_geo);
    RUN_TEST(test_lineReader_offsets);
    RUN_TEST(test_lineReader_offsets_longo);
    RUN_TEST(test_lineReader_start);
    RUN_TEST(test_radius_px);
    RUN_TEST(test_arrow_ponta);
    RUN_TEST(test_arrow_base_simetrica);
    RUN_TEST(test_trail_ordem);
    RUN_TEST(test_trail_cheio);
    return UNITY_END();
}
