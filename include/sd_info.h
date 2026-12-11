// Linha do microSD no diagnostico (POST), sem Arduino: testavel no PC.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

// bytes = SD.cardSize(). Tamanho em GB decimal (como vem escrito no cartao); abaixo de
// 1 GB, em MB. livres = espaco livre em bytes. Falha: lembra que so FAT32 e lido (cartao de 64 GB vem em exFAT).
inline void sd_size(char* out, size_t n, uint64_t bytes) {
    if (bytes >= 1000000000ULL) snprintf(out, n, "%luGB", (unsigned long)((bytes + 500000000ULL) / 1000000000ULL));
    else snprintf(out, n, "%luMB", (unsigned long)((bytes + 500000ULL) / 1000000ULL));
}

inline void sd_post_line(char* out, size_t n, bool ok, uint64_t bytes, uint64_t livres) {
    if (!ok) {
        snprintf(out, n, "[FAIL] MICROSD NAO LIDO (USE FAT32)");
    } else {
        char a[16], b[16];
        sd_size(a, sizeof(a), bytes);
        sd_size(b, sizeof(b), livres);
        snprintf(out, n, "[OK]   MICROSD %s, %s LIVRES", a, b);
    }
}
