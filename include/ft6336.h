// Driver minimo do touch capacitivo FT6336 (I2C 0x38), header-only.
// Nao chama Wire.begin(): quem usa ja inicializou o barramento.
// Calibracao de orientacao: ajuste FT6336_SWAP_XY / INVERT_X / INVERT_Y.
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "touch_logic.h"

#ifndef FT6336_I2C_ADDR
#define FT6336_I2C_ADDR 0x38
#endif
#ifndef FT6336_SWAP_XY
#define FT6336_SWAP_XY 1
#endif
#ifndef FT6336_INVERT_X
#define FT6336_INVERT_X 0
#endif
#ifndef FT6336_INVERT_Y
#define FT6336_INVERT_Y 1
#endif

namespace ft6336_detail {
inline TwoWire*& wire() { static TwoWire* w = nullptr; return w; }
inline TapDetector& tap() { static TapDetector d; return d; }
inline bool& dbgDown() { static bool d = false; return d; }

inline bool readRegs(uint8_t reg, uint8_t* buf, uint8_t len) {
    TwoWire* w = wire();
    if (!w) return false;
    w->beginTransmission(FT6336_I2C_ADDR);
    w->write(reg);
    if (w->endTransmission(false) != 0) return false;
    if (w->requestFrom((uint8_t)FT6336_I2C_ADDR, len) != len) return false;
    for (uint8_t i = 0; i < len; i++) buf[i] = w->read();
    return true;
}
}  // namespace ft6336_detail

// Pulso de reset (se rstPin >= 0) e leitura do chip ID (0xA3).
// Retorna true se o controlador respondeu no I2C.
inline bool ft6336_begin(TwoWire& wire, int8_t rstPin) {
    ft6336_detail::wire() = &wire;
    if (rstPin >= 0) {
        pinMode(rstPin, OUTPUT);
        digitalWrite(rstPin, LOW);
        delay(10);
        digitalWrite(rstPin, HIGH);
        delay(300);
    }
    uint8_t id = 0;
    bool ok = ft6336_detail::readRegs(0xA3, &id, 1);
#ifdef TOUCH_DEBUG
    Serial.printf("[touch] FT6336 %s, chip id=0x%02X\n", ok ? "ok" : "sem resposta", id);
#endif
    return ok;
}

// Verdadeiro se ha um dedo apoiado agora; x/y ja na rotacao 1 (320x240).
inline bool ft6336_read(uint16_t* x, uint16_t* y) {
    uint8_t status = 0;
    if (!ft6336_detail::readRegs(0x02, &status, 1)) return false;
    uint8_t points = status & 0x0F;
    if (points < 1 || points > 2) { ft6336_detail::dbgDown() = false; return false; }
    uint8_t b[4];
    if (!ft6336_detail::readRegs(0x03, b, 4)) return false;
    uint16_t rawX = ((uint16_t)(b[0] & 0x0F) << 8) | b[1];
    uint16_t rawY = ((uint16_t)(b[2] & 0x0F) << 8) | b[3];
    TouchPoint p = touch_map(rawX, rawY, FT6336_SWAP_XY, FT6336_INVERT_X, FT6336_INVERT_Y);
    *x = p.x;
    *y = p.y;
#ifdef TOUCH_DEBUG
    static bool wasDown = false;
    if (!wasDown) Serial.printf("[touch] raw=%u,%u -> %u,%u\n", rawX, rawY, p.x, p.y);
    wasDown = true;
#endif
    return true;
}

// Verdadeiro uma unica vez por toque (borda de pressionar).
inline bool ft6336_tap(uint16_t* x, uint16_t* y) {
    uint16_t tx = 0, ty = 0;
    bool down = ft6336_read(&tx, &ty);
    if (tap_update(ft6336_detail::tap(), down, millis())) {
        *x = tx;
        *y = ty;
        return true;
    }
    return false;
}
