// Logica pura do botao "sair" (canto inferior direito, tela 320x240) e da
// decisao de entrada no boot. Sem Arduino, testavel no PC.
#pragma once
#include <stdint.h>

constexpr int16_t EXIT_BTN_X = 272;
constexpr int16_t EXIT_BTN_Y = 218;
constexpr int16_t EXIT_BTN_W = 44;
constexpr int16_t EXIT_BTN_H = 18;
constexpr int16_t EXIT_HIT_PAD = 6;   // area de toque um pouco maior que o desenho
constexpr int16_t EXIT_SCREEN_W = 320;
constexpr int16_t EXIT_SCREEN_H = 240;

inline bool exit_hit(uint16_t x, uint16_t y) {
    int32_t x0 = EXIT_BTN_X - EXIT_HIT_PAD;
    int32_t y0 = EXIT_BTN_Y - EXIT_HIT_PAD;
    int32_t x1 = EXIT_BTN_X + EXIT_BTN_W - 1 + EXIT_HIT_PAD;
    int32_t y1 = EXIT_BTN_Y + EXIT_BTN_H - 1 + EXIT_HIT_PAD;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > EXIT_SCREEN_W - 1) x1 = EXIT_SCREEN_W - 1;
    if (y1 > EXIT_SCREEN_H - 1) y1 = EXIT_SCREEN_H - 1;
    return x >= x0 && x <= x1 && y >= y0 && y <= y1;
}

enum class BootEntry { LockScreen, LauncherMenu };

// Reinicio por software = voltou de um firmware pelo "sair": vai direto ao menu.
// Chave liga/desliga, crash ou watchdog: senha + diagnostico.
inline BootEntry boot_entry_for(bool isSoftwareReset) {
    return isSoftwareReset ? BootEntry::LauncherMenu : BootEntry::LockScreen;
}
