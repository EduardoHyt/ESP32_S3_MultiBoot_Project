#pragma once
// Logica pura do RuView (sem Arduino, testavel no PC): lista fixa das redes mais fortes
// de um arquivo WiGLE, lida so no final do arquivo (o que foi visto por ultimo).
// Memoria fixa (RV_MAX redes): nada de alocacao dinamica.

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "history_logic.h"
#include "rssi_logic.h"

constexpr int RV_MAX = 8;                           // redes mostradas
constexpr uint32_t RV_TAIL_BYTES = 24UL * 1024UL;   // so o final do arquivo (~240 linhas)

struct RvNet {
    char mac[18];
    char ssid[20];
    int rssi;
};

struct RvTable {
    RvNet net[RV_MAX];
    int count = 0;
};

// Onde comecar a ler: o final do arquivo (se maior que a janela), senao o inicio.
inline uint32_t rv_tail_start(uint32_t size) {
    return size > RV_TAIL_BYTES ? size - RV_TAIL_BYTES : 0;
}

// MAC, SSID e RSSI de uma linha WiGLE (colunas pelo cabecalho). A posicao NAO e exigida:
// uma rede vista sem fix continua sendo uma rede proxima. Falso para cabecalho, linha
// cortada, MAC vazio ou RSSI invalido/ausente. SSID oculto fica "".
inline bool rv_parse(const HistCols& cols, const char* line, RvNet* out) {
    if (cols.rssi < 0) return false;
    int ex = history_extra(cols, line);  // SSID com virgula sem aspas ocupa ex+1 campos
    if (ex < 0) return false;
    RvNet n;
    if (!csv_field(line, 0, n.mac, sizeof(n.mac)) || n.mac[0] == '\0') return false;
    size_t len = 0;
    n.ssid[0] = '\0';
    for (int k = 0; k <= ex; k++) {  // junta os campos do SSID de volta com ','
        char part[sizeof(n.ssid)];
        if (!csv_field(line, 1 + k, part, sizeof(part))) break;
        if (k > 0 && len + 1 < sizeof(n.ssid)) n.ssid[len++] = ',';
        for (const char* p = part; *p && len + 1 < sizeof(n.ssid); p++) n.ssid[len++] = *p;
        n.ssid[len] = '\0';
    }
    if (!wigle_rssi(line, history_col(cols.rssi, ex), &n.rssi)) return false;
    *out = n;
    return true;
}

// Mantem as RV_MAX redes mais fortes: o mesmo MAC fica com o maior RSSI; tabela cheia
// troca a mais fraca so se a nova for mais forte.
inline void rv_add(RvTable& t, const RvNet& n) {
    for (int i = 0; i < t.count; i++) {
        if (strcmp(t.net[i].mac, n.mac) == 0) {
            if (n.rssi > t.net[i].rssi) t.net[i] = n;
            return;
        }
    }
    if (t.count < RV_MAX) {
        t.net[t.count++] = n;
        return;
    }
    int weakest = 0;
    for (int i = 1; i < t.count; i++)
        if (t.net[i].rssi < t.net[weakest].rssi) weakest = i;
    if (n.rssi > t.net[weakest].rssi) t.net[weakest] = n;
}

// Do mais forte ao mais fraco (insercao: no maximo RV_MAX itens).
inline void rv_sort(RvTable& t) {
    for (int i = 1; i < t.count; i++) {
        RvNet tmp = t.net[i];
        int j = i - 1;
        while (j >= 0 && t.net[j].rssi < tmp.rssi) {
            t.net[j + 1] = t.net[j];
            j--;
        }
        t.net[j + 1] = tmp;
    }
}

// Texto da distancia estimada: "1.0M", "10M" ou ">99M".
inline void rv_distance_text(char* out, size_t n, int rssi) {
    float d = estimate_distance_m(rssi);
    if (d < 9.95f) snprintf(out, n, "%.1fM", (double)d);
    else if (d < 99.5f) snprintf(out, n, "%.0fM", (double)d);
    else snprintf(out, n, ">99M");
}

// Comprimento da barra de proximidade (0..maxPx): -30 dBm ou mais forte = cheia, -95 ou mais fraco = vazia.
inline int rv_bar_len(int rssi, int maxPx) {
    const int strong = -30, weak = -95;
    if (rssi >= strong) return maxPx;
    if (rssi <= weak) return 0;
    return (int)((int32_t)(rssi - weak) * maxPx / (strong - weak));
}
