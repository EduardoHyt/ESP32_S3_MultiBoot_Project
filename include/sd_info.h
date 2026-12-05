// Linha do microSD no diagnostico (POST), sem Arduino: testavel no PC.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

// bytes = SD.cardSize(). Tamanho em GB decimal (como vem escrito no cartao); abaixo de
// 1 GB, em MB. Falha: lembra que so FAT32 e lido (cartao de 64 GB vem em exFAT).
inline void sd_post_line(char* out, size_t n, bool ok, uint64_t bytes) {
    if (!ok) {
        snprintf(out, n, "[FAIL] MICROSD NAO LIDO (USE FAT32)");
    } else if (bytes >= 1000000000ULL) {
        snprintf(out, n, "[OK]   MICROSD %luGB", (unsigned long)((bytes + 500000000ULL) / 1000000000ULL));
    } else {
        snprintf(out, n, "[OK]   MICROSD %luMB", (unsigned long)((bytes + 500000ULL) / 1000000ULL));
    }
}
