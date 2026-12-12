# Spec F: evoluções - Plano de implementação

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** tela que apaga, hora de Brasília, RADAR no mais novo, filtro do GPS e apagar arquivos.

**Architecture:** regras nos headers já existentes, com teste nativo; `main.cpp` só desenha e lê.

**Tech Stack:** Arduino-ESP32, PlatformIO, Unity.

**Spec:** `docs/superpowers/specs/2026-12-10-spec-f-evolucoes-design.md`

## Global Constraints

- Só o launcher muda. Arquivos gravados continuam em UTC.
- Sem commit e sem push. Gravar só com o OK do usuário, depois dos testes pendentes dos Specs C e D.

## Review Focus

1. Um toque para acender não abre firmware nem POST. (Tarefa 2)
2. MID segurado ou apertado duas vezes em `APAGAR` não confirma sozinho. (Tarefa 3)
3. Meia-noite: 01:00 UTC vira 22:00. (Tarefa 1)
4. Arquivo WiGLE com SSID com vírgula: a data sai da coluna certa. (Tarefa 1)
5. Virada do contador do relógio e primeiro ponto do REC: o filtro não recusa. (Tarefa 1)

---

### Task 1: Regras e testes

**Files:** Modify: `include/gps_logic.h`, `include/geo_log.h`, `include/history_logic.h`, `include/sd_info.h` e os testes `test_native_gps`, `test_native_geolog`, `test_native_history` e o do `sd_info`

**Interfaces:** Produces:

```cpp
inline uint8_t hour_br(uint8_t utc);                                  // gps_logic.h
struct GeoFilter { bool has = false; double lat = 0, lon = 0; uint32_t ms = 0; uint8_t jumps = 0; };
inline bool geo_accept(GeoFilter& f, bool hdopOk, double hdop, double lat, double lon, uint32_t nowMs);  // geo_log.h
inline bool wigle_date(const HistCols& c, const char* line, char out[20]);  // history_logic.h; "AAAA-MM-DD HH:MM:SS"
inline void sd_post_line(char* out, size_t n, bool ok, uint64_t bytes, uint64_t livres);  // sd_info.h
```

- [ ] **Step 1: Testes:**

```cpp
TEST_ASSERT_EQUAL_UINT8(22, hour_br(1));
TEST_ASSERT_EQUAL_UINT8(12, hour_br(15));

GeoFilter f;
TEST_ASSERT_FALSE(geo_accept(f, true, 5.1, -23.5, -46.6, 1000));
TEST_ASSERT_TRUE(geo_accept(f, true, 1.0, -23.5, -46.6, 1000));
TEST_ASSERT_TRUE(geo_accept(f, false, 99.9, -23.5001, -46.6, 2000));   // 11 m em 1 s
for (int i = 0; i < 5; i++) TEST_ASSERT_FALSE(geo_accept(f, true, 1.0, -23.6, -46.6, 3000 + i * 1000));
TEST_ASSERT_TRUE(geo_accept(f, true, 1.0, -23.6, -46.6, 8000));        // 6o seguido: aceita

char d[20];
HistCols c = history_default_cols(LogKind::Wigle);
TEST_ASSERT_TRUE(wigle_date(c, "AA:BB:CC:DD:EE:FF,Casa,[WPA2],2026-12-10 21:00:05,6,-60,-23.5,-46.6,0,5,WIFI", d));
TEST_ASSERT_EQUAL_STRING("2026-12-10 21:00:05", d);
TEST_ASSERT_TRUE(wigle_date(c, "AA:BB:CC:DD:EE:FF,Casa, 2,[WPA2],2026-12-10 21:00:05,6,-60,-23.5,-46.6,0,5,WIFI", d));
TEST_ASSERT_FALSE(wigle_date(c, "AA:BB:CC:DD:EE:FF,Casa,[WPA2],,6,-60,-23.5,-46.6,0,5,WIFI", d));

sd_post_line(line, sizeof(line), true, 64000000000ULL, 30000000000ULL);
TEST_ASSERT_EQUAL_STRING("[OK]   MICROSD 64GB, 30GB LIVRES", line);
```

  Mais: salto com `nowMs` depois da virada do `uint32_t` continua certo; a linha do GPS termina em `BRT` com a hora convertida.
- [ ] **Step 2:** ver falhar, implementar (ano entre 2000 e 2099 na data; tempo por subtração sem sinal) e ver passar: `pio test -e native`.

### Task 2: Tela, hora, RADAR e REC

**Files:** Modify: `src/main.cpp`

- [ ] **Step 1: Tela.** `lastInputMs` atualizado no `idle()` a cada toque ou evento do joystick. No `loop()`, no menu: 2 min depois, luz em LOW e sem desenhar; novo evento acende, limpa o `tapLatch` e zera o alvo. Ao entrar no menu, `lastInputMs = millis()`.
- [ ] **Step 2: Hora.** `gps_status_line` com `hour_br`.
- [ ] **Step 3: RADAR.** `runRuViewApp` escolhe o arquivo pela maior `wigle_date`, lendo os 512 B finais e descartando a primeira linha cortada e a última sem `\n`.
- [ ] **Step 4: REC.** `geoRecTick` chama `geo_accept` antes de gravar; `geoRecStart` zera o filtro.
- [ ] **Step 5:** `pio run`. Esperado: SUCCESS.

### Task 3: Apagar e espaço

**Files:** Modify: `src/main.cpp`

- [ ] **Step 1:** botão `APAGAR` em x = 124 no mapa do Histórico. O toque abre a pergunta: limpa o latch, foco em `NAO`, espera com `idle(30)`. Só toque no alvo `SIM` confirma.
- [ ] **Step 2:** com `SIM`: recusa se `geoRec && geoFileOpen` e o caminho for `geoPath`; senão fecha o arquivo do mapa, `SD.remove`, `scanHistory` e volta à lista, mantendo a página (limitada ao total).
- [ ] **Step 3:** no POST, calcular `SD.totalBytes() - SD.usedBytes()` e passar ao `sd_post_line`.
- [ ] **Step 4:** `pio test -e native`, `pio run`, e `CLAUDE.md` com as cinco mudanças e as medições.

### Task 4: Gravar e conferir (com o OK do usuário)

- [ ] Gravar o launcher e fazer a conferência do spec.
