#pragma once
// Carga das redes antigas do mapa ao vivo: so o quadrado em volta do GPS. Ao recarregar, as redes
// que ja estavam na lista e continuam perto ficam; do cartao entram so as da parte nova.
#include <stdint.h>

struct LiveSquare { int32_t cx, cy, r; bool valid; };  // valid = carga inteira

inline bool live_in(const LiveSquare& s, int32_t x, int32_t y) {
    return x >= s.cx - s.r && x <= s.cx + s.r && y >= s.cy - s.r && y <= s.cy + s.r;
}

// Guardar este ponto lido do cartao? Nao, se a carga anterior ja o pos na lista.
inline bool live_add(const LiveSquare& now, const LiveSquare& old, int32_t x, int32_t y) {
    return live_in(now, x, y) && !(old.valid && live_in(old, x, y));
}

// Tira da lista o que saiu do quadrado novo. Carga anterior incompleta: zera. Devolve o novo n.
template <typename P>
int live_prune(P* p, int n, const LiveSquare& now, const LiveSquare& old) {
    if (!old.valid) return 0;
    int k = 0;
    for (int i = 0; i < n; i++)
        if (live_in(now, p[i].x17, p[i].y17)) p[k++] = p[i];
    return k;
}
