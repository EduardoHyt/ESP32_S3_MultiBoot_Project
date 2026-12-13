#pragma once
// Gravacao das redes vistas ao vivo pelo launcher no formato WiGLE 1.4 (o mesmo que o
// Historico e o wigle.net leem) e tabela das redes ao vivo do mapa. Logica pura, sem Arduino.
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

constexpr const char WIGLE_PRE_HEADER[] =
    "WigleWifi-1.4,appRelease=1.0,model=CyberDeck,release=1.0,device=ESP32-S3,display=ST7789,"
    "board=ESP32-S3,brand=CyberDeck";
constexpr const char WIGLE_COL_HEADER[] =
    "MAC,SSID,AuthMode,FirstSeen,Channel,RSSI,CurrentLatitude,CurrentLongitude,AltitudeMeters,AccuracyMeters,Type";

// wifi_auth_mode_t do ESP-IDF -> texto WiGLE.
inline const char* wigle_auth(uint8_t m) {
    switch (m) {
        case 0: return "[OPEN]";
        case 1: return "[WEP]";
        case 2: return "[WPA-PSK]";
        case 3: return "[WPA2-PSK]";
        case 4: return "[WPA-WPA2-PSK]";
        case 5: return "[WPA2-EAP]";
        case 6: return "[WPA3-PSK]";
        case 7: return "[WPA2-WPA3-PSK]";
        default: return "[UNKNOWN]";
    }
}

inline void wigle_filename(char* out, size_t n, uint16_t Y, uint8_t M, uint8_t D, uint8_t h, uint8_t m, uint8_t s) {
    snprintf(out, n, "/geo/wifi_%04u%02u%02u_%02u%02u%02u.csv", Y, M, D, h, m, s);
}

inline void wigle_time(char* out, size_t n, uint16_t Y, uint8_t M, uint8_t D, uint8_t h, uint8_t m, uint8_t s) {
    snprintf(out, n, "%04u-%02u-%02u %02u:%02u:%02u", Y, M, D, h, m, s);
}

// Uma linha WiGLE, sem quebra de linha. SSID entre aspas (aspas internas dobradas) so quando
// tiver ',' ou '"'; caractere de controle vira '?' (uma quebra de linha criaria uma rede falsa). Devolve o tamanho escrito.
inline size_t wigle_line(char* out, size_t n, const uint8_t mac[6], const char* ssid, uint8_t auth,
                         const char* firstSeen, uint8_t ch, int rssi, double lat, double lon, double altM,
                         double accM) {
    char s[80];
    size_t k = 0;
    bool quote = strchr(ssid, ',') || strchr(ssid, '"');
    if (quote) s[k++] = '"';
    for (const char* p = ssid; *p && k + 3 < sizeof(s); p++) {
        if (*p == '"') s[k++] = '"';
        unsigned char c = (unsigned char)*p;  // sem sinal: acento (>= 0x80) nao e controle
        s[k++] = (c < 0x20 || c == 0x7F) ? '?' : *p;
    }
    if (quote) s[k++] = '"';
    s[k] = '\0';
    int w = snprintf(out, n, "%02X:%02X:%02X:%02X:%02X:%02X,%s,%s,%s,%u,%d,%.6f,%.6f,%.1f,%.1f,WIFI", mac[0],
                     mac[1], mac[2], mac[3], mac[4], mac[5], s, wigle_auth(auth), firstSeen, (unsigned)ch, rssi,
                     lat, lon, altM, accM);
    if (w < 0) return 0;
    return (size_t)w < n ? (size_t)w : n - 1;
}

// Rede vista ao vivo: posicao (pixels do zoom 17) de onde o sinal foi mais forte.
struct LiveNet {
    uint8_t mac[6];
    int8_t rssi;
    uint8_t ch;
    uint8_t auth;
    char ssid[33];
    int32_t x17, y17;
};

// Acrescenta ou atualiza pelo MAC. Ja vista: canal sempre; RSSI, SSID e posicao so se o
// sinal estiver mais forte. Devolve o indice; -1 = rede nova com a tabela cheia.
// `gravar` (opcional) sai true quando esta passada traz informacao nova sobre a rede: a 1a vez
// que ela aparece, ou quando o sinal melhorou (a posicao guardada passa a ser a melhor que temos).
// Sem isso o log de Wi-Fi repetiria as mesmas redes a cada varredura, ~1,4 MB por hora parado.
// Com a tabela cheia nao da para acompanhar a rede, entao ela vale como nova.
inline int live_upsert(LiveNet* t, int* n, int max, const uint8_t mac[6], const char* ssid, int8_t rssi,
                       uint8_t ch, uint8_t auth, int32_t x17, int32_t y17, bool* gravar = nullptr) {
    int i = 0;
    while (i < *n && memcmp(t[i].mac, mac, 6) != 0) i++;
    bool novo = i == *n;
    if (novo) {
        if (*n >= max) {
            if (gravar) *gravar = true;
            return -1;
        }
        (*n)++;
        memcpy(t[i].mac, mac, 6);
    }
    LiveNet& r = t[i];
    r.ch = ch;
    bool melhor = novo || rssi > r.rssi;
    if (gravar) *gravar = melhor;
    if (melhor) {
        r.rssi = rssi;
        r.auth = auth;
        r.x17 = x17;
        r.y17 = y17;
        strncpy(r.ssid, ssid, sizeof(r.ssid) - 1);
        r.ssid[sizeof(r.ssid) - 1] = '\0';
    }
    return i;
}
