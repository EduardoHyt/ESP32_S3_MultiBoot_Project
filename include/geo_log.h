// Logica pura da gravacao do trajeto do GPS no SD (sem Arduino), testavel no PC.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#define GEO_LOG_DIR "/geo"
// O historico reconhece os trajetos do launcher por este cabecalho.
#define GEO_LOG_HEADER "utc,lat,lon,alt_m,sats,hdop"
constexpr uint32_t GEO_LOG_PERIOD_MS = 1000;  // um ponto por segundo com fix
constexpr uint32_t GEO_LOG_FLUSH_MS = 5000;   // a chave pode cortar a energia a qualquer momento

// /geo/AAAAMMDD_HHMMSS.csv (hora UTC do GPS) ou /geo/semhora_NNNN.csv.
inline void geo_log_filename(char* out, size_t n, bool timeValid, uint16_t Y, uint8_t M, uint8_t D,
                             uint8_t h, uint8_t m, uint8_t s, uint16_t seq) {
    if (timeValid)
        snprintf(out, n, GEO_LOG_DIR "/%04u%02u%02u_%02u%02u%02u.csv", Y, M, D, h, m, s);
    else
        snprintf(out, n, GEO_LOG_DIR "/semhora_%04u.csv", seq);
}

// Poe "_k" antes do ".csv": parar e religar o REC no mesmo segundo guarda
// /geo/AAAAMMDD_HHMMSS_1.csv em vez de perder a data do nome. Sem espaco no buffer
// (precisa caber "_65535.csv"), deixa o nome como esta.
inline void geo_log_suffix(char* path, size_t n, uint16_t k) {
    size_t len = strlen(path);
    if (len < 4 || len + 7 > n) return;
    snprintf(path + len - 4, n - (len - 4), "_%u.csv", (unsigned)k);
}

inline void geo_log_line(char* out, size_t n, uint8_t h, uint8_t m, uint8_t s, double lat, double lon,
                         double altM, uint32_t sats, double hdop) {
    snprintf(out, n, "%02u:%02u:%02u,%.6f,%.6f,%.1f,%lu,%.1f", h, m, s, lat, lon, altM,
             (unsigned long)sats, hdop);
}

// Depois de um flush: o cartao tem menos bytes do que foi escrito (tirado ou cheio).
inline bool log_write_failed(size_t written, size_t onCard) { return onCard < written; }

// Distancia em metros entre dois pontos (haversine, raio medio da Terra).
inline double geo_distance_m(double lat1, double lon1, double lat2, double lon2) {
    const double R = 6371000.0;
    const double k = M_PI / 180.0;
    double dLat = (lat2 - lat1) * k;
    double dLon = (lon2 - lon1) * k;
    double a = sin(dLat / 2) * sin(dLat / 2) +
               cos(lat1 * k) * cos(lat2 * k) * sin(dLon / 2) * sin(dLon / 2);
    return 2 * R * atan2(sqrt(a), sqrt(1 - a));
}

// Filtro do REC: recusa sinal ruim (HDOP > 5) e salto acima de 250 km/h desde o ultimo ponto
// aceito. Depois de 5 saltos seguidos aceita: o errado pode ter sido o anterior.
struct GeoFilter { bool has = false; double lat = 0, lon = 0; uint32_t ms = 0; uint8_t jumps = 0; };

inline bool geo_accept(GeoFilter& f, bool hdopOk, double hdop, double lat, double lon, uint32_t nowMs) {
    if (hdopOk && hdop > 5.0) return false;
    if (f.has && f.jumps < 5) {
        double maxM = (nowMs - f.ms) / 1000.0 * (250.0 / 3.6);
        if (geo_distance_m(f.lat, f.lon, lat, lon) > maxM) { f.jumps++; return false; }
    }
    f.has = true;
    f.lat = lat;
    f.lon = lon;
    f.ms = nowMs;
    f.jumps = 0;
    return true;
}
