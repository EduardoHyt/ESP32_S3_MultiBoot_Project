// Logica pura do joystick 5D (UP/DWN/LFT/RHT/MID): debounce, repeticao e escolha
// do proximo alvo de foco. Sem Arduino, testavel no PC (test/test_native_joystick).
// Quem chama le os pinos (ativos em LOW) e monta a mascara JOY_*.
#pragma once
#include <stdint.h>

constexpr uint8_t JOY_UP = 1, JOY_DOWN = 2, JOY_LEFT = 4, JOY_RIGHT = 8, JOY_MID = 16;

constexpr uint32_t JOY_DEBOUNCE_MS = 30;      // mascara igual por este tempo vira estavel
constexpr uint32_t JOY_REPEAT_FIRST_MS = 400; // cima/baixo segurados: 1a repeticao
constexpr uint32_t JOY_REPEAT_MS = 120;       // depois, a cada

enum class JoyEvent : uint8_t { None, Up, Down, Left, Right, Select };

struct JoyState {
    uint8_t raw = 0;          // ultima mascara lida
    uint32_t rawSince = 0;    // desde quando ela esta igual
    uint8_t stable = 0;       // mascara aceita depois do debounce
    uint32_t nextRepeat = 0;  // proximo instante de repeticao (so cima/baixo)
};

inline JoyEvent joy_event_of(uint8_t mask) {
    switch (mask) {
        case JOY_UP: return JoyEvent::Up;
        case JOY_DOWN: return JoyEvent::Down;
        case JOY_LEFT: return JoyEvent::Left;
        case JOY_RIGHT: return JoyEvent::Right;
        case JOY_MID: return JoyEvent::Select;
        default: return JoyEvent::None;  // nada ou mais de uma direcao
    }
}

// Chame a cada leitura dos pinos. Devolve no maximo um evento por chamada.
inline JoyEvent joy_update(JoyState& s, uint8_t pressedMask, uint32_t nowMs) {
    if (pressedMask != s.raw) {
        s.raw = pressedMask;
        s.rawSince = nowMs;
        return JoyEvent::None;
    }
    if (nowMs - s.rawSince < JOY_DEBOUNCE_MS) return JoyEvent::None;

    if (s.raw != s.stable) {
        s.stable = s.raw;
        JoyEvent e = joy_event_of(s.stable);
        s.nextRepeat = nowMs + JOY_REPEAT_FIRST_MS;
        return e;
    }
    // Estavel e igual: so cima/baixo repetem.
    if ((s.stable == JOY_UP || s.stable == JOY_DOWN) && (int32_t)(nowMs - s.nextRepeat) >= 0) {
        s.nextRepeat = nowMs + JOY_REPEAT_MS;
        return joy_event_of(s.stable);
    }
    return JoyEvent::None;
}
