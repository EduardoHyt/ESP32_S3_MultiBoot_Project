#ifndef ICONS_PLACEHOLDER_H
#define ICONS_PLACEHOLDER_H

#include <Arduino.h>

// Tamanho recomendado para os ícones na tela 320x240 (Grid 2x2): 96x82 px (RGB565)
// Rode o script tools/convert_icons.py nas suas imagens originais para gerar os arrays reais.

#define ICON_WIDTH  96
#define ICON_HEIGHT 82

// Cor transparente chave (Chroma Key) para desenhar sobre o fundo Matrix animado
#define CHROMA_KEY_COLOR 0x0000

#endif // ICONS_PLACEHOLDER_H
