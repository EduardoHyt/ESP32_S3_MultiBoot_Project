#pragma once
// Logica pura do mapa offline (sem Arduino). Os quadrados ficam no SD em
// /mapa/<z>/<x>/<y>.565 (256x256, RGB565 big-endian), gerados por tools/mapa/gerar_mapa.py.
// Os pontos sao guardados em pixels globais do zoom 17 (Web Mercator); num zoom z o pixel e
// o do zoom 17 deslocado (17 - z) bits. Mesma projecao do gerador (tools/mapa/tiles.py).
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "history_logic.h"

constexpr uint8_t MAP_ZMIN = 12, MAP_ZMAX = 17;
constexpr int MAP_MAX_POINTS = 40000;
constexpr int16_t MAP_TAP_RADIUS = 10, MAP_FIT_W = 304, MAP_FIT_H = 176;
constexpr int32_t MAP_TILE = 256;

// Pixel global no zoom 17 (mundo = 2^25 px), arredondado para baixo.
inline void map_px17(double lon, double lat, int32_t* x, int32_t* y) {
    const double world = 33554432.0;  // 256 * 2^17
    const double pi = 3.14159265358979323846;
    double r = lat * pi / 180.0;
    *x = (int32_t)floor((lon + 180.0) / 360.0 * world);
    *y = (int32_t)floor((1.0 - log(tan(r) + 1.0 / cos(r)) / pi) / 2.0 * world);
}

struct MapView { int32_t cx17 = 0, cy17 = 0; uint8_t z = MAP_ZMIN; };

// Canto superior esquerdo da vista w x h, em pixels globais do zoom v.z.
inline void map_origin(const MapView& v, int16_t w, int16_t h, int32_t* x0, int32_t* y0) {
    int s = 17 - v.z;
    *x0 = (v.cx17 >> s) - w / 2;  // shift aritmetico = floor tambem para negativos
    *y0 = (v.cy17 >> s) - h / 2;
}

// Pedaco de um quadrado (tx, ty) que vai para a tela: origem (sx, sy) no quadrado,
// destino (dx, dy) na tela, tamanho w x h.
struct TileBlit { int32_t tx, ty; int16_t sx, sy, dx, dy, w, h; };

namespace map_detail {
inline int32_t tile_of(int32_t px) { return px >> 8; }  // floor(px / 256)
inline int32_t max32(int32_t a, int32_t b) { return a > b ? a : b; }
inline int32_t min32(int32_t a, int32_t b) { return a < b ? a : b; }
}  // namespace map_detail

// Recortes que cobrem a vista, linha a linha (ty, depois tx). Devolve quantos (no maximo max).
// tx/ty podem sair negativos ou alem do mapa: o arquivo nao existe e o chamador pinta preto.
inline int map_blits(const MapView& v, int16_t w, int16_t h, TileBlit* out, int max) {
    using namespace map_detail;
    int32_t x0, y0;
    map_origin(v, w, h, &x0, &y0);
    int n = 0;
    for (int32_t ty = tile_of(y0); ty <= tile_of(y0 + h - 1); ty++) {
        for (int32_t tx = tile_of(x0); tx <= tile_of(x0 + w - 1); tx++) {
            if (n >= max) return n;
            int32_t px = tx * MAP_TILE, py = ty * MAP_TILE;
            int32_t ax = max32(x0, px), ay = max32(y0, py);
            int32_t bx = min32(x0 + w, px + MAP_TILE), by = min32(y0 + h, py + MAP_TILE);
            out[n++] = {tx, ty, (int16_t)(ax - px), (int16_t)(ay - py), (int16_t)(ax - x0),
                        (int16_t)(ay - y0), (int16_t)(bx - ax), (int16_t)(by - ay)};
        }
    }
    return n;
}

// Muda o zoom em delta, limitado a 12..17. O centro nao muda.
inline void map_zoom(MapView& v, int delta) {
    int z = (int)v.z + delta;
    if (z < MAP_ZMIN) z = MAP_ZMIN;
    if (z > MAP_ZMAX) z = MAP_ZMAX;
    v.z = (uint8_t)z;
}

// Arrastar o dedo dx para a direita leva o mapa junto: o centro anda dx (no zoom atual)
// para a esquerda.
inline void map_pan(MapView& v, int16_t dx, int16_t dy) {
    int32_t k = (int32_t)1 << (17 - v.z);
    v.cx17 -= (int32_t)dx * k;
    v.cy17 -= (int32_t)dy * k;
}

// Posicao na tela de um ponto (pixels do zoom 17). Falso se cair fora da vista w x h.
inline bool map_to_screen(const MapView& v, int32_t x17, int32_t y17, int16_t w, int16_t h,
                          int16_t* sx, int16_t* sy) {
    int32_t x0, y0;
    map_origin(v, w, h, &x0, &y0);
    int s = 17 - v.z;
    int32_t x = (x17 >> s) - x0, y = (y17 >> s) - y0;
    if (x < 0 || y < 0 || x >= w || y >= h) return false;
    *sx = (int16_t)x;
    *sy = (int16_t)y;
    return true;
}

// Maior zoom em que a caixa (pixels do zoom 17) cabe em w x h. Nada cabe ou caixa vazia
// (min > max, nenhum ponto): 12.
inline uint8_t map_fit(int32_t minx17, int32_t miny17, int32_t maxx17, int32_t maxy17, int16_t w, int16_t h) {
    if (minx17 > maxx17 || miny17 > maxy17) return MAP_ZMIN;
    for (int z = MAP_ZMAX; z > MAP_ZMIN; z--) {
        int s = 17 - z;
        if (((maxx17 - minx17) >> s) <= w && ((maxy17 - miny17) >> s) <= h) return (uint8_t)z;
    }
    return MAP_ZMIN;
}

// Indice do ponto de tela mais proximo de (tx, ty) dentro do raio; -1 se nenhum.
inline int map_nearest(const int16_t* sx, const int16_t* sy, int n, int16_t tx, int16_t ty, int16_t radius) {
    int best = -1;
    int32_t bestD = (int32_t)radius * radius;
    for (int i = 0; i < n; i++) {
        int32_t dx = sx[i] - tx, dy = sy[i] - ty;
        int32_t d = dx * dx + dy * dy;
        if (d <= bestD) { bestD = d; best = i; }
    }
    return best;
}

inline void map_tile_path(char* out, size_t n, uint8_t z, int32_t tx, int32_t ty) {
    snprintf(out, n, "/mapa/%u/%ld/%ld.565", (unsigned)z, (long)tx, (long)ty);
}

// Quadro de informacao de uma linha WiGLE: SSID ("(oculta)" se vazio; com virgulas sem aspas
// junta os campos), "-55 dBm" e MAC. Falso se a linha nao confere com as colunas.
inline bool map_popup_wigle(const HistCols& c, const char* line, char* l1, char* l2, char* l3, size_t n) {
    int ex = history_extra(c, line);
    if (ex < 0 || n == 0) return false;
    if (!csv_field(line, 0, l3, n)) return false;
    l1[0] = '\0';
    char part[64];
    for (int i = 0; i <= ex; i++) {
        if (!csv_field(line, 1 + i, part, sizeof(part))) return false;
        size_t used = strlen(l1);
        snprintf(l1 + used, n - used, i ? ",%s" : "%s", part);
    }
    if (l1[0] == '\0') snprintf(l1, n, "(oculta)");
    char r[16];
    if (c.rssi >= 0 && csv_field(line, history_col(c.rssi, ex), r, sizeof(r)) && r[0])
        snprintf(l2, n, "%s dBm", r);
    else
        snprintf(l2, n, "? dBm");
    return true;
}

// Quadro de informacao de uma linha do trajeto (utc,lat,lon,...): hora e "lat lon".
inline bool map_popup_geo(const char* line, char* l1, char* l2, size_t n) {
    char a[24], b[24];
    if (!csv_field(line, 0, l1, n) || !csv_field(line, 1, a, sizeof(a)) || !csv_field(line, 2, b, sizeof(b)))
        return false;
    char* ea = nullptr;
    char* eb = nullptr;
    double lat = strtod(a, &ea), lon = strtod(b, &eb);
    if (ea == a || eb == b) return false;
    snprintf(l2, n, "%.5f %.5f", lat, lon);
    return true;
}

// ---------- Ao vivo: raio, seta e trajeto ----------

// Metros -> pixels do zoom 17 na latitude dada (Web Mercator).
inline int32_t map_radius_px17(double lat, double meters) {
    const double pi = 3.14159265358979323846;
    double mpp = 40075016.686 * cos(lat * pi / 180.0) / 33554432.0;
    return (int32_t)floor(meters / mpp);
}

// Seta do GPS: 3 vertices; [0] = ponta (rumo 0 = para cima, 90 = direita), base a +-140 graus.
inline void map_arrow(int16_t cx, int16_t cy, double courseDeg, int16_t len, int16_t* xs, int16_t* ys) {
    const double pi = 3.14159265358979323846;
    const double ang[3] = {0.0, 140.0, -140.0};
    for (int i = 0; i < 3; i++) {
        double r = (courseDeg + ang[i]) * pi / 180.0;
        double l = i == 0 ? len : len * 0.6;
        xs[i] = (int16_t)(cx + lround(l * sin(r)));
        ys[i] = (int16_t)(cy - lround(l * cos(r)));
    }
}

// Ultimos 'cap' pontos (pixels do zoom 17) num anel sobre um buffer externo de 2*cap int32.
struct MapTrail {
    int32_t* xy = nullptr;
    int cap = 0, head = 0, n = 0;  // head = proxima posicao a escrever
    void push(int32_t x17, int32_t y17) {
        if (cap <= 0) return;
        xy[2 * head] = x17;
        xy[2 * head + 1] = y17;
        head = (head + 1) % cap;
        if (n < cap) n++;
    }
    void get(int i, int32_t* x17, int32_t* y17) const {  // i = 0 e o mais antigo
        int k = (head - n + i + cap) % cap;
        *x17 = xy[2 * k];
        *y17 = xy[2 * k + 1];
    }
};
