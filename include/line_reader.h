#pragma once
// Leitor de arquivo linha a linha com buffer fixo (512 B), sem alocar. Corta linhas maiores
// que o buffer de saida e ignora '\r'. Guarda a posicao no arquivo do 1o byte da ultima linha
// devolvida (lineStart), para reabrir so aquela linha depois (seek).
// F precisa de int read(uint8_t*, size_t) (File do Arduino ou um falso nos testes).
#include <stddef.h>
#include <stdint.h>

template <typename F>
struct LineReaderT {
    F& f;
    uint8_t buf[512];
    int pos = 0;
    int len = 0;
    uint32_t at;             // posicao no arquivo do proximo byte a consumir
    uint32_t lineStart = 0;  // posicao do 1o byte da ultima linha devolvida por next()

    explicit LineReaderT(F& file, uint32_t start = 0) : f(file), at(start) {}

    bool next(char* out, size_t n) {
        size_t used = 0;
        bool gotAny = false;
        lineStart = at;
        while (true) {
            if (pos >= len) {
                len = f.read(buf, sizeof(buf));
                pos = 0;
                if (len <= 0) {
                    len = 0;
                    out[used] = '\0';
                    return gotAny;
                }
            }
            char c = (char)buf[pos++];
            at++;
            gotAny = true;
            if (c == '\n') break;
            if (c != '\r' && used + 1 < n) out[used++] = c;
        }
        out[used] = '\0';
        return true;
    }
};
