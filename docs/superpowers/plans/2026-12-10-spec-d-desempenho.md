# Spec D: desempenho - Plano de implementação

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** ler o cartão a 16 MHz e carregar as redes antigas sem travar o mapa ao vivo.

**Architecture:** a regra de quais redes manter ou guardar fica em `include/live_load.h`, testada no PC. O `main.cpp` lê um pouco por volta do laço.

**Tech Stack:** Arduino-ESP32, PlatformIO, Unity.

**Spec:** `docs/superpowers/specs/2026-12-10-spec-d-desempenho-design.md`

## Global Constraints

- Sem memória extra na PSRAM e sem alocação no laço. Só o launcher muda.
- Sem commit e sem push. Gravar só com o OK do usuário.
- Começar só depois do Spec C gravado e conferido.

## Review Focus

1. Cartão tirado no meio da carga: sem travar; a próxima carga começa do zero. (Tarefa 2)
2. Sair ou ligar o REC durante a carga: arquivo fechado, REC grava. (Tarefa 2)
3. Lista cheia (50.000): para e mostra o aviso de parcial. (Tarefa 2)
4. Tocar numa rede durante a carga: abre o quadro certo. (Tarefa 2)
5. Sem cartão: duas tentativas de montagem não deixam o launcher lento demais. (Tarefa 1)

---

### Task 1: Cartão a 16 MHz e medição

**Files:** Modify: `src/main.cpp` (`ensureSd`, `mapDrawTiles`)

- [ ] **Step 1:** `ensureSd()`: constantes `SD_HZ = 16000000` e `SD_HZ_SLOW = 4000000`; `static bool sdSlow`. Cartão montado que falha marca `sdSlow = true`. Montar com `SD.begin(PIN_SD_CS, spiBus(), hz)`; falhou a 16 MHz, `SD.end()` e tentar a 4 MHz.
- [ ] **Step 2:** sob `#ifdef MAP_TIMING`, escrever no `Serial` a velocidade do cartão e o tempo de `mapDrawTiles`.
- [ ] **Step 3:** `pio run -e esp32-s3-devkitc-1`, com e sem `PLATFORMIO_BUILD_FLAGS=-DMAP_TIMING`. Esperado: SUCCESS nos dois.

### Task 2: Redes antigas aos poucos

**Files:** Create: `include/live_load.h`, `test/test_native_liveload/test_main.cpp` · Modify: `src/main.cpp`

**Interfaces:** Produces:

```cpp
struct LiveSquare { int32_t cx, cy, r; bool valid; };  // valid = carga inteira
bool live_in(const LiveSquare& s, int32_t x, int32_t y);            // dentro, borda inclusive
bool live_add(const LiveSquare& now, const LiveSquare& old, int32_t x, int32_t y);
template <typename P> int live_prune(P* p, int n, const LiveSquare& now, const LiveSquare& old);  // novo n
```

- [ ] **Step 1: Testes** (quadrado antigo em 0,0 e novo em 150,0, os dois com r=100):

```cpp
struct Pt { int32_t x17, y17; };
static const LiveSquare A{0, 0, 100, true}, B{150, 0, 100, true}, NADA{0, 0, 0, false};

void test_borda() {
    TEST_ASSERT_TRUE(live_in(A, 100, -100));
    TEST_ASSERT_FALSE(live_in(A, 101, 0));
}
void test_guarda_so_o_que_e_novo() {
    TEST_ASSERT_TRUE(live_add(B, A, 200, 0));   // so no novo
    TEST_ASSERT_FALSE(live_add(B, A, 80, 0));   // nos dois: ja esta na lista
    TEST_ASSERT_FALSE(live_add(B, A, 0, 0));    // so no antigo
}
void test_sem_carga_anterior_guarda_tudo() { TEST_ASSERT_TRUE(live_add(B, NADA, 80, 0)); }
void test_prune_mantem_a_ordem() {
    Pt p[] = {{0, 0}, {60, 0}, {-50, 0}, {90, 10}};
    TEST_ASSERT_EQUAL_INT(2, live_prune(p, 4, B, A));
    TEST_ASSERT_EQUAL_INT32(60, p[0].x17);
    TEST_ASSERT_EQUAL_INT32(90, p[1].x17);
}
void test_prune_zera_se_a_anterior_nao_terminou() {
    Pt p[] = {{60, 0}};
    TEST_ASSERT_EQUAL_INT(0, live_prune(p, 1, B, NADA));
}
```

- [ ] **Step 2:** ver falhar (`pio test -e native -f test_native_liveload`), escrever `live_load.h` e ver passar.
- [ ] **Step 3:** em `main.cpp`, trocar `liveLoadOld` por:
  - `void liveLoadStart(cx, cy, lat)`: `live_prune` e começa no primeiro arquivo WiGLE.
  - `bool liveLoadTick()`: até `LIVE_LOAD_MS = 8` ms; true se pede redesenho (1 s ou fim). Leitura que acaba antes de `f.size()` ou arquivo que não abre marca a carga como incompleta.
  - No laço: recarga só com `!liveLoading`; `liveLoadTick()` só com `!in.drag.dragging`.
  - `liveExit()` fecha o arquivo. Rodapé `LENDO k/n`. Remover `liveProgress`. Tempo total no log com `MAP_TIMING`.
- [ ] **Step 4:** `pio test -e native` e `pio run`. Esperado: tudo passa.

### Task 3: Documentar e medir

- [ ] **Step 1:** `CLAUDE.md`: mapa ao vivo sem pausa do REC, cartão a 16 MHz, `MAP_TIMING`, RAM e flash.
- [ ] **Step 2 (com o OK do usuário):** gravar o launcher com `MAP_TIMING`, fazer a conferência do spec e anotar os tempos. Depois, gravar a versão normal.
