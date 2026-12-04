#pragma once
// Leitura do RSSI de uma linha WiGLE e estimativa de distancia para o RuView.
// Usa csv_field de history_logic.h (indice base 0).

#include <stdlib.h>
#include <math.h>
#include "history_logic.h"

// Le o campo rssiCol da linha WiGLE. Retorna false se estiver vazio,
// nao numerico, ou fora da faixa -127..0 dBm.
inline bool wigle_rssi(const char* line, int rssiCol, int* out) {
    char f[16];
    if (!csv_field(line, rssiCol, f, sizeof(f))) return false;
    if (f[0] == '\0') return false;

    char* end = nullptr;
    long v = strtol(f, &end, 10);
    if (end == f || *end != '\0') return false;   // nao numerico
    if (v < -127 || v > 0) return false;          // fora da faixa
    *out = (int)v;
    return true;
}

// Distancia estimada em metros a partir do RSSI.
// Referencia: -59 dBm a 1 m, expoente de perda 2.0 (valores padrao,
// ajustaveis depois). d = 10^((-59 - rssi) / 20).
inline float estimate_distance_m(int rssi) {
    return (float)pow(10.0, (-59.0 - (double)rssi) / 20.0);
}

// Cor RGB565 do ponto pela faixa de RSSI: forte (>= -60) verde,
// medio (-61..-75) amarelo, fraco (<= -76) vermelho. Faixas sao decisao minha.
inline uint16_t rssi_color(int rssi) {
    if (rssi >= -60) return 0x07E0;  // verde
    if (rssi >= -75) return 0xFFE0;  // amarelo
    return 0xF800;                   // vermelho
}
