// Logica pura do estado do GPS (sem Arduino), testavel no PC.
#pragma once
#include <stdint.h>

constexpr uint32_t GPS_STALE_MS = 3000;       // sem sentenca ha mais que isso = sem dados
constexpr uint32_t GPS_POST_WINDOW_MS = 1500; // tempo de espera por NMEA no diagnostico

enum class GpsState { NoData, Searching, Fix };

inline GpsState gps_state(uint32_t sentencesOk, uint32_t msSinceLastSentence,
                          bool locationValid, uint32_t locationAgeMs) {
    if (sentencesOk == 0 || msSinceLastSentence > GPS_STALE_MS) return GpsState::NoData;
    if (locationValid && locationAgeMs <= GPS_STALE_MS) return GpsState::Fix;
    return GpsState::Searching;
}

inline const char* gps_state_label(GpsState s) {
    switch (s) {
        case GpsState::Fix: return "FIX OK";
        case GpsState::Searching: return "BUSCANDO SATS";
        default: return "SEM DADOS";
    }
}
