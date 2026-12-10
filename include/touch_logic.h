// Logica pura do touch (sem Arduino): conversao dos valores crus do XPT2046 (touch
// resistivo, 12 bits) para a tela em rotacao 1 (320x240), leitura da pressao e deteccao de
// "toque" (borda solto->apoiado), para que um dedo apoiado conte uma vez so.
#pragma once
#include <stdint.h>

constexpr uint32_t TAP_MIN_INTERVAL_MS = 150;
constexpr uint16_t TOUCH_SCREEN_MAX_X = 319;
constexpr uint16_t TOUCH_SCREEN_MAX_Y = 239;

struct TouchPoint { uint16_t x; uint16_t y; };

// Resultado de uma leitura do controlador. Error = leitura sem sentido (chip ausente):
// nao sabemos se ha dedo, entao o detector fica como estava (evita "soltou e apertou" falso).
enum class TouchSample { Up, Down, Error };

// ---------- XPT2046 ----------
// Pressao (z da TFT_eSPI: 4095 + z1 - z2; ela devolve 0 em vez de 4095). Solto: perto de 0.
// Dedo: algumas centenas ou mais. Os valores crus de x/y tem 12 bits (0..4095): sem o chip
// respondendo (T_DO solto, T_CS sem ligacao) o MISO le so 1 e o cru vem 8191 -> Error.
constexpr uint16_t XPT_Z_MIN = 400;
constexpr uint16_t XPT_RAW_MAX = 4095;

inline TouchSample xpt_classify(uint16_t z, uint16_t rawX, uint16_t rawY) {
    if (rawX > XPT_RAW_MAX || rawY > XPT_RAW_MAX) return TouchSample::Error;
    return z >= XPT_Z_MIN ? TouchSample::Down : TouchSample::Up;
}

// Calibracao em valores crus. swapXY: o eixo X da tela vem do Y cru. Os limites (xMin..xMax,
// yMin..yMax) sao dos eixos da tela, ja depois da troca. Cru fora dos limites vai para a borda.
struct XptCal {
    uint16_t xMin, xMax, yMin, yMax;
    bool swapXY, invertX, invertY;
};

inline uint16_t xpt_scale(uint16_t v, uint16_t lo, uint16_t hi, uint16_t outMax) {
    if (hi <= lo || v <= lo) return 0;
    if (v >= hi) return outMax;
    return (uint16_t)((uint32_t)(v - lo) * outMax / (hi - lo));
}

inline TouchPoint xpt_map(uint16_t rawX, uint16_t rawY, const XptCal& c) {
    uint16_t a = c.swapXY ? rawY : rawX;
    uint16_t b = c.swapXY ? rawX : rawY;
    uint16_t x = xpt_scale(a, c.xMin, c.xMax, TOUCH_SCREEN_MAX_X);
    uint16_t y = xpt_scale(b, c.yMin, c.yMax, TOUCH_SCREEN_MAX_Y);
    if (c.invertX) x = TOUCH_SCREEN_MAX_X - x;
    if (c.invertY) y = TOUCH_SCREEN_MAX_Y - y;
    return {x, y};
}

// Tela em pe (rotacao 0, 240x320). A calibracao (XPT_CAL_*) foi medida deitada (rotacao 1);
// no ST7789 a rotacao 1 e MX|MV, entao x_deitado = y_em_pe e y_deitado = 239 - x_em_pe.
inline TouchPoint xpt_to_portrait(TouchPoint p) {
    return {(uint16_t)(TOUCH_SCREEN_MAX_Y - p.y), p.x};
}

// Calibracao a partir de 4 toques nas cruzes TL, TR, BL, BR, que ficam a XPT_CAL_MARGIN px
// das bordas. Descobre se os eixos estao trocados/invertidos e estende os limites ate a borda.
constexpr int16_t XPT_CAL_MARGIN = 10;

inline void xpt_cal_axis(const uint16_t v[4], bool leftRight, uint16_t screenMax,
                         uint16_t& lo, uint16_t& hi, bool& invert) {
    // leftRight: TL+BL x TR+BR; senao TL+TR x BL+BR.
    int32_t a = leftRight ? (v[0] + v[2]) / 2 : (v[0] + v[1]) / 2;
    int32_t b = leftRight ? (v[1] + v[3]) / 2 : (v[2] + v[3]) / 2;
    invert = a > b;
    int32_t l = invert ? b : a, h = invert ? a : b;
    int32_t span = screenMax - 2 * XPT_CAL_MARGIN;
    int32_t ext = span > 0 ? (h - l) * XPT_CAL_MARGIN / span : 0;
    l -= ext;
    h += ext;
    lo = (uint16_t)(l < 0 ? 0 : (l > XPT_RAW_MAX ? XPT_RAW_MAX : l));
    hi = (uint16_t)(h < 0 ? 0 : (h > XPT_RAW_MAX ? XPT_RAW_MAX : h));
}

inline XptCal xpt_cal_from_corners(const uint16_t rx[4], const uint16_t ry[4]) {
    int32_t dX = (int32_t)(rx[1] + rx[3]) - (rx[0] + rx[2]);
    int32_t dY = (int32_t)(ry[1] + ry[3]) - (ry[0] + ry[2]);
    XptCal c{};
    c.swapXY = (dY < 0 ? -dY : dY) > (dX < 0 ? -dX : dX);
    const uint16_t* sx = c.swapXY ? ry : rx;  // fonte do X da tela
    const uint16_t* sy = c.swapXY ? rx : ry;
    xpt_cal_axis(sx, true, TOUCH_SCREEN_MAX_X, c.xMin, c.xMax, c.invertX);
    xpt_cal_axis(sy, false, TOUCH_SCREEN_MAX_Y, c.yMin, c.yMax, c.invertY);
    return c;
}

// wasDown = true: um dedo ja apoiado quando o detector nasce nao conta como toque.
struct TapDetector { bool wasDown = true; uint32_t lastTapMs = 0; };

inline bool tap_update(TapDetector& d, bool down, uint32_t nowMs,
                       uint32_t minIntervalMs = TAP_MIN_INTERVAL_MS) {
    bool rising = down && !d.wasDown;
    d.wasDown = down;
    if (!rising) return false;
    if ((uint32_t)(nowMs - d.lastTapMs) < minIntervalMs) return false;
    d.lastTapMs = nowMs;
    return true;
}

inline bool tap_update_sample(TapDetector& d, TouchSample s, uint32_t nowMs,
                              uint32_t minIntervalMs = TAP_MIN_INTERVAL_MS) {
    if (s == TouchSample::Error) return false;
    return tap_update(d, s == TouchSample::Down, nowMs, minIntervalMs);
}

// Guarda um toque ocorrido durante uma espera ate o laco principal ler.
struct TapLatch { bool pending = false; uint16_t x = 0; uint16_t y = 0; };

inline void latch_put(TapLatch& l, uint16_t x, uint16_t y) {
    if (l.pending) return;
    l.pending = true;
    l.x = x;
    l.y = y;
}

inline bool latch_take(TapLatch& l, uint16_t* x, uint16_t* y) {
    if (!l.pending) return false;
    l.pending = false;
    *x = l.x;
    *y = l.y;
    return true;
}

// ---------- Arraste (mapa) ----------
// Toque que nao se afasta mais de MAP_DRAG_PX do aperto vira Tap ao soltar (na posicao do
// aperto). Passou disso, vira arraste: Move com o deslocamento desde a ultima leitura (o 1o
// conta desde o aperto) e nada ao soltar.
constexpr int16_t MAP_DRAG_PX = 6;
struct DragState { bool down = false; bool dragging = false; uint16_t x0 = 0, y0 = 0, lx = 0, ly = 0; };
enum class DragEv { None, Tap, Move };
struct DragOut { DragEv ev = DragEv::None; int16_t dx = 0, dy = 0; uint16_t x = 0, y = 0; };

inline DragOut drag_update(DragState& s, bool down, uint16_t x, uint16_t y) {
    DragOut o;
    if (!down) {
        if (s.down && !s.dragging) { o.ev = DragEv::Tap; o.x = s.x0; o.y = s.y0; }
        s.down = false;
        s.dragging = false;
        return o;
    }
    if (!s.down) {
        s.down = true;
        s.dragging = false;
        s.x0 = s.lx = x;
        s.y0 = s.ly = y;
        return o;
    }
    int16_t dx = (int16_t)(x - s.lx), dy = (int16_t)(y - s.ly);
    if (!s.dragging) {
        int16_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
        if (ax <= MAP_DRAG_PX && ay <= MAP_DRAG_PX) return o;
        s.dragging = true;
    }
    s.lx = x;
    s.ly = y;
    if (dx == 0 && dy == 0) return o;
    o.ev = DragEv::Move; o.dx = dx; o.dy = dy; o.x = x; o.y = y;
    return o;
}
