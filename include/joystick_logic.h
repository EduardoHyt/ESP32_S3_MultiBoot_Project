// Logica pura do joystick 5D (UP/DWN/LFT/RHT/MID): debounce, repeticao e escolha
// do proximo alvo de foco. Sem Arduino, testavel no PC (test/test_native_joystick).
// Quem chama le os pinos (ativos em LOW) e monta a mascara JOY_*.
#pragma once
#include <stdint.h>

constexpr uint8_t JOY_UP = 1, JOY_DOWN = 2, JOY_LEFT = 4, JOY_RIGHT = 8, JOY_MID = 16;
constexpr uint8_t JOY_BACK = 32;  // RST do modulo (GPIO 4): no launcher = voltar

constexpr uint32_t JOY_DEBOUNCE_MS = 30;      // mascara igual por este tempo vira estavel
constexpr uint32_t JOY_REPEAT_FIRST_MS = 400; // cima/baixo segurados: 1a repeticao
constexpr uint32_t JOY_REPEAT_MS = 120;       // depois, a cada

enum class JoyEvent : uint8_t { None, Up, Down, Left, Right, Select, Back };

struct JoyState {
    uint8_t raw = 0;          // ultima mascara lida
    uint32_t rawSince = 0;    // desde quando ela esta igual
    uint8_t stable = 0;       // mascara aceita depois do debounce
    uint32_t nextRepeat = 0;  // proximo instante de repeticao (so cima/baixo)
    uint32_t stableSince = 0; // desde quando 'stable' tem o valor atual
    bool holdDone = false;    // joy_hold ja disparou para este aperto
};

constexpr uint32_t MAP_HOLD_MS = 600;  // MID segurado no mapa: troca mapa <-> botoes

inline JoyEvent joy_event_of(uint8_t mask) {
    switch (mask) {
        case JOY_UP: return JoyEvent::Up;
        case JOY_DOWN: return JoyEvent::Down;
        case JOY_LEFT: return JoyEvent::Left;
        case JOY_RIGHT: return JoyEvent::Right;
        case JOY_MID: return JoyEvent::Select;
        case JOY_BACK: return JoyEvent::Back;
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
        s.stableSince = nowMs;
        s.holdDone = false;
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

// Verdadeiro uma vez quando 'mask' esta estavel ha ms ou mais (chame depois de joy_update).
inline bool joy_hold(JoyState& s, uint8_t mask, uint32_t nowMs, uint32_t ms) {
    if (s.stable != mask || s.holdDone || nowMs - s.stableSince < ms) return false;
    s.holdDone = true;
    return true;
}

// Marauder: a tela de toque dele se divide em 3 faixas (cima / selecionar / baixo, de
// cima para baixo). O joystick segurado "toca" no meio da faixa certa: cima -> 1a,
// MID ou direita -> 2a, baixo -> 3a. 'stable' e a mascara ja sem tremida (JoyState.stable).
inline bool joy_touch_zone(uint8_t stable, int16_t w, int16_t h, uint16_t* x, uint16_t* y) {
    int zone;
    if (stable == JOY_UP) zone = 0;
    else if (stable == JOY_MID || stable == JOY_RIGHT) zone = 1;
    else if (stable == JOY_DOWN) zone = 2;
    else return false;
    *x = (uint16_t)(w / 2);
    *y = (uint16_t)(h / 3 * zone + h / 6);
    return true;
}

// ---------- Foco: alvos que a tela ja aceita por toque ----------

struct FocusRect { int16_t x, y, w, h; };

inline void focus_center(const FocusRect& r, uint16_t* x, uint16_t* y) {
    *x = (uint16_t)(r.x + r.w / 2);
    *y = (uint16_t)(r.y + r.h / 2);
}

// Indice ao entrar numa lista de alvos: o salvo (se ainda valido; ex.: volta ao menu no
// item de onde saiu), senao o 1o alvo se o joystick ja foi usado, senao sem cursor (-1).
inline int focus_enter(int saved, int n, bool joyUsed) {
    if (n <= 0) return -1;
    if (saved >= 0 && saved < n) return saved;
    return joyUsed ? 0 : -1;
}

// Alvo tocado em (x,y): o 1o cujo retangulo, crescido 'pad' px de cada lado, contem o
// ponto; -1 se nenhum (toque fora dos alvos nao faz nada).
inline int focus_hit(const FocusRect* t, int n, int32_t x, int32_t y, int16_t pad) {
    for (int i = 0; i < n; i++) {
        if (x >= t[i].x - pad && x < t[i].x + t[i].w + pad &&
            y >= t[i].y - pad && y < t[i].y + t[i].h + pad)
            return i;
    }
    return -1;
}

// Lista [linhas..., botoes fixos] cujo numero de linhas mudou (ex.: pagina do historico):
// indice equivalente na lista nova. Botao continua o mesmo botao; linha fica na faixa
// (sem linhas: 1o botao).
inline int focus_keep_role(int idx, int oldRows, int newRows) {
    if (idx >= oldRows) return idx - oldRows + newRows;
    if (newRows <= 0) return 0;
    return idx < newRows ? idx : newRows - 1;
}

// Proximo alvo na direcao 'dir' a partir de 'cur'. -1 sem alvos; 0 se cur esta fora
// da faixa (sem foco ainda, ou a lista encolheu); cur se nao ha alvo na direcao.
// Escore: distancia no eixo da direcao + 2x a do outro eixo (prefere alinhados).
inline int focus_move(const FocusRect* t, int n, int cur, JoyEvent dir) {
    if (n <= 0) return -1;
    if (cur < 0 || cur >= n) return 0;
    if (dir == JoyEvent::None || dir == JoyEvent::Select) return cur;
    int32_t cx = t[cur].x + t[cur].w / 2;
    int32_t cy = t[cur].y + t[cur].h / 2;
    int best = cur;
    int32_t bestScore = 0;
    for (int i = 0; i < n; i++) {
        if (i == cur) continue;
        int32_t dx = t[i].x + t[i].w / 2 - cx;
        int32_t dy = t[i].y + t[i].h / 2 - cy;
        int32_t main_, side;
        switch (dir) {
            case JoyEvent::Up: main_ = -dy; side = dx; break;
            case JoyEvent::Down: main_ = dy; side = dx; break;
            case JoyEvent::Left: main_ = -dx; side = dy; break;
            default: main_ = dx; side = dy; break;  // Right
        }
        if (main_ <= 0) continue;  // so o que esta estritamente na direcao
        int32_t score = main_ + 2 * (side < 0 ? -side : side);
        if (best == cur || score < bestScore) {
            best = i;
            bestScore = score;
        }
    }
    return best;
}

// ---------- Cursor sobre a grade da Geo ----------
// Apagar o contorno do cursor com preto tambem apaga os pixels da grade (linhas em x e y
// multiplos de 'step') que ele cruza. Lista o que redesenhar, na ordem: topo, base,
// esquerda, direita. Borda sobre uma linha da grade = a borda inteira; senao, so os pontos.
struct GridSeg { int16_t x, y, len; bool horiz; };

inline int focus_grid_repair(int16_t x, int16_t y, int16_t w, int16_t h, int16_t step, GridSeg* out, int max) {
    int n = 0;
    auto on = [step](int v) { return ((v % step) + step) % step == 0; };
    auto first = [step](int v) { int r = ((v % step) + step) % step; return r ? v + step - r : v; };
    const int16_t rows[2] = {y, (int16_t)(y + h - 1)};
    for (int16_t row : rows) {
        if (on(row)) { if (n < max) out[n++] = {x, row, w, true}; continue; }
        for (int gx = first(x); gx < x + w && n < max; gx += step) out[n++] = {(int16_t)gx, row, 1, true};
    }
    const int16_t cols[2] = {x, (int16_t)(x + w - 1)};
    for (int16_t col : cols) {
        if (on(col)) { if (n < max) out[n++] = {col, y, h, false}; continue; }
        for (int gy = first(y); gy < y + h && n < max; gy += step) out[n++] = {col, (int16_t)gy, 1, false};
    }
    return n;
}
