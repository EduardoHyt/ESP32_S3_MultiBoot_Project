// Logica pura do touch (sem Arduino): mapeamento de coordenadas do painel
// FT6336 (240x320 retrato) para a tela em rotacao 1 (320x240) e deteccao de
// "toque" (borda solto->apoiado), para que um dedo apoiado conte uma vez so.
#pragma once
#include <stdint.h>

constexpr uint32_t TAP_MIN_INTERVAL_MS = 150;
constexpr uint16_t TOUCH_SCREEN_MAX_X = 319;
constexpr uint16_t TOUCH_SCREEN_MAX_Y = 239;

struct TouchPoint { uint16_t x; uint16_t y; };

inline TouchPoint touch_map(uint16_t rawX, uint16_t rawY, bool swapXY, bool invertX, bool invertY) {
    uint16_t x = swapXY ? rawY : rawX;
    uint16_t y = swapXY ? rawX : rawY;
    if (x > TOUCH_SCREEN_MAX_X) x = TOUCH_SCREEN_MAX_X;
    if (y > TOUCH_SCREEN_MAX_Y) y = TOUCH_SCREEN_MAX_Y;
    if (invertX) x = TOUCH_SCREEN_MAX_X - x;
    if (invertY) y = TOUCH_SCREEN_MAX_Y - y;
    return {x, y};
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

// Resultado de uma leitura do controlador. Error = I2C falhou: nao sabemos se ha
// dedo, entao o detector fica como estava (evita "soltou e apertou" falso).
enum class TouchSample { Up, Down, Error };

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
