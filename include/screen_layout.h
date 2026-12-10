// Tamanho da tela do launcher. O aparelho e usado em pe (retrato), com o joystick embaixo:
// ST7789 2,8" em rotacao 0, 240x320 (igual ao Marauder e ao Bruce). Use estas constantes
// em vez de numeros soltos no desenho e no toque.
#pragma once
#include <stdint.h>

constexpr int16_t SCREEN_W = 240;
constexpr int16_t SCREEN_H = 320;
constexpr int16_t SCREEN_CX = SCREEN_W / 2;
constexpr int16_t SCREEN_CY = SCREEN_H / 2;
