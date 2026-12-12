# Spec A: falhas do launcher - Plano de implementação

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** corrigir as cinco falhas do launcher descritas no Spec A.

**Architecture:** a lógica nova (quem sai da lista, escrita falhou, SSID limpo) entra em `include/*.h` com teste no PC. `src/main.cpp` só chama essa lógica e cuida de tela, memória e cartão.

**Tech Stack:** C++17, Arduino-ESP32 pelo PlatformIO, TFT_eSPI, Unity (testes nativos).

**Spec:** `docs/superpowers/specs/2026-12-10-spec-a-falhas-launcher-design.md`

## Global Constraints

- Mapas continuam deitados (320x240); menu continua em pé (240x320).
- Nenhuma biblioteca nova; nada de alocar memória em laço de desenho ou leitura.
- Não mexer em firmwares, pinos, velocidade do SD nem `partitions.csv`.
- Commit e push só quando o usuário pedir: nenhuma tarefa faz commit.
- `pio` = `~/.platformio/penv/Scripts/pio.exe`.

## Review Focus

1. Mais de 256 trajetos e uma só varredura de Wi-Fi: a varredura fica na lista. (Tarefa 2)
2. Nome de Wi-Fi com acento: sai igual no arquivo, sem `?`. (Tarefa 3)
3. Cartão com arquivo recém-criado e nada a mais gravado: não é erro. (Tarefa 4)
4. Sem PSRAM ou sem memória ao girar: o launcher segue sem framebuffer, sem reiniciar. (Tarefa 1, inspeção)
5. REC falha com o aparelho parado no mapa ao vivo: o aviso aparece mesmo sem se mover. (Tarefa 4, aparelho)

---

### Task 1: Mapas retos e sem travar (1.1 e 1.5)

**Files:**
- Modify: `src/main.cpp:241-262` (`setup`, `screenPortrait`), `src/main.cpp:1480-1485` (`mapInputStart`)

**Interfaces:**
- Produces: `void menuFbResize(int16_t w, int16_t h)`, antes de `setup()`.

Só desenho e leitura de periférico: não há teste no PC; a prova é compilar e conferir no aparelho.

- [ ] **Step 1: Criar `menuFbResize`.** Faz `menuFb.deleteSprite()`, `menuFb.setColorDepth(16)` e `menuFbReady = menuFb.createSprite(w, h) != nullptr`. A ordem importa: `createSprite` num sprite já criado devolve o antigo sem mudar a medida.
- [ ] **Step 2: Usar nos dois lugares.** No `setup()`, troca as duas linhas atuais por `menuFbResize(SCREEN_W, SCREEN_H)`. No `screenPortrait()`, depois do `if` que sai quando a rotação já é a pedida: em pé `(SCREEN_W, SCREEN_H)`, deitado `(LAND_W, LAND_H)`.
- [ ] **Step 3: Limitar `mapInputStart()`.** Constante `MAP_RELEASE_MS = 3000`; o laço para quando `millis() - start >= MAP_RELEASE_MS`.
- [ ] **Step 4: Conferir quem usa `menuFb` sem memória.** `renderMenuFrame`, `runMapView` e `runLiveMap` já testam `menuFbReady`; confirmar que nenhum outro caminho desenha no `menuFb` sem essa checagem.
- [ ] **Step 5: Compilar.** `pio run -e esp32-s3-devkitc-1`. Esperado: `SUCCESS`. O build do Bruce pode ter trocado o toolchain; se ele baixar pacotes, é esperado.

### Task 2: Histórico com 256 arquivos (1.2)

**Files:**
- Modify: `include/history_logic.h` (fim do arquivo), `src/main.cpp:928-998`
- Test: `test/test_native_history/test_main.cpp`

**Interfaces:**
- Produces: `template <typename E> int history_slot(const E* list, int n, int max, const char* path, LogKind kind)`; `E` tem `.path` (texto) e `.kind` (`LogKind`). Devolve o índice onde gravar: `n` se há vaga, o índice de quem sai, ou -1 se o arquivo novo não entra.

- [ ] **Step 1: Escrever os testes** (e os `RUN_TEST`):

```cpp
struct SlotEntry { char path[72]; LogKind kind; };

void test_slot_com_vaga() {
    SlotEntry l[2] = {{"/geo/20261201_100000.csv", LogKind::GeoTrack}};
    TEST_ASSERT_EQUAL(1, history_slot(l, 1, 2, "/geo/20261202_100000.csv", LogKind::GeoTrack));
}

void test_slot_cheia_sai_o_mais_antigo() {
    SlotEntry l[2] = {{"/geo/20261202_100000.csv", LogKind::GeoTrack},
                      {"/geo/20261201_100000.csv", LogKind::GeoTrack}};
    TEST_ASSERT_EQUAL(1, history_slot(l, 2, 2, "/geo/20261203_100000.csv", LogKind::GeoTrack));
    TEST_ASSERT_EQUAL(-1, history_slot(l, 2, 2, "/geo/20261130_100000.csv", LogKind::GeoTrack));
}

void test_slot_trajetos_nao_expulsam_wigle() {
    SlotEntry l[3] = {{"/wardrive_1.log", LogKind::Wigle},
                      {"/geo/20261201_100000.csv", LogKind::GeoTrack},
                      {"/geo/20261202_100000.csv", LogKind::GeoTrack}};
    TEST_ASSERT_EQUAL(1, history_slot(l, 3, 3, "/geo/20261203_100000.csv", LogKind::GeoTrack));
}

void test_slot_wigle_entra_no_lugar_de_trajeto() {
    SlotEntry l[2] = {{"/geo/20261202_100000.csv", LogKind::GeoTrack},
                      {"/geo/20261201_100000.csv", LogKind::GeoTrack}};
    TEST_ASSERT_EQUAL(1, history_slot(l, 2, 2, "/wardrive_1.log", LogKind::Wigle));
}

void test_slot_empate_sai_do_tipo_novo() {
    SlotEntry l[3] = {{"/geo/20261201_100000.csv", LogKind::GeoTrack},
                      {"/geo/20261202_100000.csv", LogKind::GeoTrack},
                      {"/wardrive_1.log", LogKind::Wigle}};
    TEST_ASSERT_EQUAL(2, history_slot(l, 3, 3, "/wardrive_2.log", LogKind::Wigle));
    TEST_ASSERT_EQUAL(-1, history_slot(l, 0, 0, "/wardrive_2.log", LogKind::Wigle));
}
```

- [ ] **Step 2: Ver falhar.** `pio test -e native -f test_native_history`. Esperado: erro de compilação, `history_slot` não existe.
- [ ] **Step 3: Implementar `history_slot`.** Lista cheia: conta cada tipo somando o arquivo novo; o tipo com mais perde o mais antigo (empate: o tipo do novo). O mais antigo é o que fica por último pelo `history_before`, e o arquivo novo concorre se for desse tipo.
- [ ] **Step 4: Ver passar.** Mesmo comando. Esperado: `PASSED`.
- [ ] **Step 5: Usar no `main.cpp`.**
  - `HIST_MAX = 256`; nova `HIST_MAX_NOPSRAM = 64`; `HistEntry* histList = nullptr; int histCap = 0;`.
  - Início do `scanHistory()`: se `histList` for nulo, tenta `ps_malloc` de 256; se falhar, `malloc` de 64; `histCap` recebe o que conseguiu (0 se nada). Nunca libera.
  - `histConsider()`: a checagem do tamanho do caminho vem antes. Depois, `slot = history_slot(...)`. Se `histCount >= histCap`, marca `histTruncated`. Se `slot < 0`, sai. Se `slot == histCount`, incrementa. Grava em `histList[slot]`.
- [ ] **Step 6: Compilar.** `pio run -e esp32-s3-devkitc-1`. Esperado: `SUCCESS`.

### Task 3: Nome de Wi-Fi malicioso (1.4)

**Files:**
- Modify: `include/wigle_writer.h:40-60` (`wigle_line`)
- Test: `test/test_native_wigle/test_main.cpp`

- [ ] **Step 1: Escrever o teste** (e os `RUN_TEST`):

```cpp
void test_wigle_line_troca_controle() {
    char out[192];
    wigle_line(out, sizeof(out), MAC, "a\r\nb\x7F", 3, "2026-12-10 10:00:00", 6, -50, -23.5, -46.6, 700, 5);
    TEST_ASSERT_NOT_NULL(strstr(out, ",a??b?,"));
    TEST_ASSERT_NULL(strpbrk(out, "\r\n\x7F"));
}

void test_wigle_line_mantem_acento() {
    char out[192];
    wigle_line(out, sizeof(out), MAC, "Caf\xC3\xA9", 3, "2026-12-10 10:00:00", 6, -50, -23.5, -46.6, 700, 5);
    TEST_ASSERT_NOT_NULL(strstr(out, ",Caf\xC3\xA9,"));
}
```

- [ ] **Step 2: Ver falhar.** `pio test -e native -f test_native_wigle`. Esperado: `test_wigle_line_troca_controle` falha.
- [ ] **Step 3: Implementar na cópia do SSID.** Compare como `unsigned char`; com `char` de sinal, os acentos seriam trocados.
- [ ] **Step 4: Ver passar.** Mesmo comando. Esperado: `PASSED`.

### Task 4: REC avisa quando não salva (1.3)

**Files:**
- Modify: `include/geo_log.h`, `src/main.cpp:828-836` (`geoRecTick`), `src/main.cpp:1700` (`liveWifiTick`), `src/main.cpp:1914` (laço do `runLiveMap`)
- Test: `test/test_native_geolog/test_main.cpp`

**Interfaces:**
- Produces: `inline bool log_write_failed(size_t written, size_t onCard)`: verdadeiro se o cartão tem menos do que foi escrito.

- [ ] **Step 1: Escrever o teste** (e o `RUN_TEST`):

```cpp
void test_log_write_failed() {
    TEST_ASSERT_FALSE(log_write_failed(0, 0));
    TEST_ASSERT_FALSE(log_write_failed(500, 500));
    TEST_ASSERT_FALSE(log_write_failed(500, 900));
    TEST_ASSERT_TRUE(log_write_failed(500, 440));
}
```

- [ ] **Step 2: Ver falhar.** `pio test -e native -f test_native_geolog`. Esperado: erro de compilação.
- [ ] **Step 3: Implementar a função** e ver passar com o mesmo comando.
- [ ] **Step 4: Trajeto.** Em `geoRecTick()`, logo após o `flush`: se `log_write_failed(geoFile.position(), geoFile.size())`, então `geoErr = "ERRO DE ESCRITA NO SD"`, `geoRecStop()` e `return true`. O `size()` do core relê o tamanho no cartão depois de uma escrita.
- [ ] **Step 5: Wi-Fi.** Em `liveWifiTick()`, após o `flush`, o mesmo teste com `wigFile`: `wigErr = "ERRO WIFI LOG"` e `wigClose()`.
- [ ] **Step 6: Aviso no mapa ao vivo.** No laço do `runLiveMap()`, guardar o último `geoErr` e o último `wigErr`; quando um mudar, `dirty = true`, com ou sem fix. Não zerar `geoRecChanged` ali: a tela Geo o usa.

### Task 5: Conferência final

**Files:**
- Modify: `CLAUDE.md` (Arquitetura, Medições, Pendências)

- [ ] **Step 1: Todos os testes.** `pio test -e native`. Esperado: os 174 atuais mais 8 novos, sem falha.
- [ ] **Step 2: Compilar e anotar.** `pio run -e esp32-s3-devkitc-1`. Esperado: `SUCCESS`, dentro de 1.572.864 B.
- [ ] **Step 3: Atualizar o `CLAUDE.md`:** RAM e flash medidas; a regra "o `menuFb` muda de medida com `screenPortrait`"; a lista do Histórico (256 na PSRAM); e, em Pendências, a conferência abaixo.
- [ ] **Step 4: Conferir no aparelho com o usuário** (gravar só com o OK dele):
  - mapa do Histórico e mapa ao vivo retos e na tela inteira;
  - entrar e voltar ao menu 10 vezes sem falha;
  - tirar o cartão durante o REC: aviso em até ~5 s, também parado no mapa ao vivo.
