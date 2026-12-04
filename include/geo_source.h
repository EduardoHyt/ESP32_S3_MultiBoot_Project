#pragma once
// Filtro dos arquivos de /geo que o GeoMap e o RuView podem ler.
// Aceita CSV (WiGLE do Marauder/Bruce e trajetos do launcher).
// Ignora arquivos do Ghost ESP (prefixo "ghost", sem diferenciar maiusculas).

#include <string.h>
#include <ctype.h>

inline bool geo_source_accepted(const char* basename) {
    if (!basename) return false;
    size_t n = strlen(basename);

    // Extensao .csv, sem diferenciar maiusculas
    if (n < 4) return false;
    const char* ext = basename + n - 4;
    if (tolower((unsigned char)ext[0]) != '.' ||
        tolower((unsigned char)ext[1]) != 'c' ||
        tolower((unsigned char)ext[2]) != 's' ||
        tolower((unsigned char)ext[3]) != 'v') {
        return false;
    }

    // Prefixo "ghost", sem diferenciar maiusculas
    const char* ghost = "ghost";
    for (size_t i = 0; i < 5; i++) {
        if (basename[i] == '\0') return true;
        if (tolower((unsigned char)basename[i]) != ghost[i]) return true;
    }
    return false;
}
