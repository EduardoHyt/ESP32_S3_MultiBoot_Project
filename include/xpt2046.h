// Driver minimo do touch resistivo XPT2046, header-only, pela TFT_eSPI (TOUCH_CS no
// platformio.ini). O touch divide o SPI com a tela e o SD; a TFT_eSPI baixa a velocidade
// para SPI_TOUCH_FREQUENCY durante a leitura. Conversao e pressao: touch_logic.h.
// Calibracao: XPT_CAL_* medidos na tela do usuario em 2026-12-09 (rotacao 1). Para refazer,
// grave com -DTOUCH_DEBUG: a tela de calibracao pede os 4 cantos e mostra os valores.
#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>
#include "touch_logic.h"

#ifndef XPT_CAL_X_MIN
#define XPT_CAL_X_MIN 142
#endif
#ifndef XPT_CAL_X_MAX
#define XPT_CAL_X_MAX 3805
#endif
#ifndef XPT_CAL_Y_MIN
#define XPT_CAL_Y_MIN 206
#endif
#ifndef XPT_CAL_Y_MAX
#define XPT_CAL_Y_MAX 3781
#endif
#ifndef XPT_CAL_SWAP_XY
#define XPT_CAL_SWAP_XY 1
#endif
#ifndef XPT_CAL_INVERT_X
#define XPT_CAL_INVERT_X 0
#endif
#ifndef XPT_CAL_INVERT_Y
#define XPT_CAL_INVERT_Y 0
#endif

namespace xpt2046_detail {
inline TFT_eSPI*& tft() { static TFT_eSPI* t = nullptr; return t; }
inline TapDetector& tap() { static TapDetector d; return d; }
// true: tela em pe (rotacao 0). A tela de calibracao (-DTOUCH_DEBUG) usa a rotacao 1.
inline bool& portrait() { static bool p = true; return p; }
inline XptCal& cal() {
    static XptCal c = {XPT_CAL_X_MIN, XPT_CAL_X_MAX, XPT_CAL_Y_MIN, XPT_CAL_Y_MAX,
                       XPT_CAL_SWAP_XY != 0, XPT_CAL_INVERT_X != 0, XPT_CAL_INVERT_Y != 0};
    return c;
}
}  // namespace xpt2046_detail

// Coordenadas da tela em pe (padrao) ou deitada (so a tela de calibracao).
inline void xpt2046_set_portrait(bool p) { xpt2046_detail::portrait() = p; }

// Troca a calibracao em uso (tela de calibracao). O padrao vem de XPT_CAL_*.
inline void xpt2046_set_cal(const XptCal& c) { xpt2046_detail::cal() = c; }

// Leitura crua (para calibrar): z e x/y como vem do chip.
inline uint16_t xpt2046_raw(uint16_t* rx, uint16_t* ry) {
    TFT_eSPI* t = xpt2046_detail::tft();
    if (!t) return 0;
    uint16_t z = t->getTouchRawZ();
    t->getTouchRaw(rx, ry);
    return z;
}

// Chame depois do tft.init(). Retorna true se o chip responde (cru dentro de 12 bits).
inline bool xpt2046_begin(TFT_eSPI& tft) {
    xpt2046_detail::tft() = &tft;
    bool ok = false;
    for (uint8_t i = 0; i < 5 && !ok; i++) {
        uint16_t rx = 0, ry = 0;
        uint16_t z = xpt2046_raw(&rx, &ry);
        ok = xpt_classify(z, rx, ry) != TouchSample::Error;
        delay(2);
    }
    Serial.println(ok ? "[touch] XPT2046 ok" : "[touch] XPT2046 sem resposta");
    return ok;
}

// Up, Down (x/y na tela em pe, 240x320; deitada so na calibracao) ou Error. A pressao e lida antes e depois da
// posicao: se o dedo saiu no meio, a posicao lida e lixo e conta como Up.
inline TouchSample xpt2046_sample(uint16_t* x, uint16_t* y) {
    uint16_t rx = 0, ry = 0;
    TouchSample s = xpt_classify(xpt2046_raw(&rx, &ry), rx, ry);
    if (s != TouchSample::Down) return s;
    if (xpt_classify(xpt2046_detail::tft()->getTouchRawZ(), rx, ry) != TouchSample::Down)
        return TouchSample::Up;
    TouchPoint p = xpt_map(rx, ry, xpt2046_detail::cal());
    if (xpt2046_detail::portrait()) p = xpt_to_portrait(p);
    *x = p.x;
    *y = p.y;
    return TouchSample::Down;
}

// Verdadeiro se ha um dedo apoiado agora.
inline bool xpt2046_read(uint16_t* x, uint16_t* y) {
    return xpt2046_sample(x, y) == TouchSample::Down;
}

// Verdadeiro uma unica vez por toque (borda de pressionar). Error nao conta como soltar.
inline bool xpt2046_tap(uint16_t* x, uint16_t* y) {
    uint16_t tx = 0, ty = 0;
    TouchSample s = xpt2046_sample(&tx, &ty);
    if (tap_update_sample(xpt2046_detail::tap(), s, millis())) {
        *x = tx;
        *y = ty;
        return true;
    }
    return false;
}
