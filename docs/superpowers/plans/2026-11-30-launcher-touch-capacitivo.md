# Launcher: Touch Capacitivo FT6336 + "Sair" + GPS Básico — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Launcher do cyber-deck operado pelo touch capacitivo FT6336, com botão "sair" reutilizável pelos firmwares, volta direta ao menu após reinício por software, e GPS NEO-M8N lendo dados reais.

**Architecture:** Lógica pura (mapeamento de coordenadas, detecção de toque, área do "sair", decisão de boot, estado do GPS) fica em headers sem dependência de Arduino, testados no PC com Unity (`pio test -e native`). Headers de hardware (`ft6336.h`, `launcher_exit.h`) envolvem essa lógica com `Wire`/ESP-IDF e são verificados por build + checklist no aparelho.

**Tech Stack:** PlatformIO, Arduino-ESP32 (core 3.x na época; hoje o launcher fixa `platform = espressif32@9.0.0`, core 4.0.0), TFT_eSPI 2.5.x (só tela), Wire (I2C), TinyGPSPlus, Unity (testes nativos), MinGW-w64 gcc no Windows.

**Spec:** `docs/superpowers/specs/2026-11-30-launcher-touch-capacitivo-design.md`

> **Estado em 2026-12-04:** Tasks 1 a 5 feitas, código na `main`. Na Task 6, a documentação (passos 4 e 5) foi feita; a validação no aparelho (passos 1 a 3) passou para `docs/checklist-primeira-ligacao.md`.
>
> **Substituído — tela de senha e `boot_entry_for`:** no commit `d0ebd0e` (2026-12-02) a senha foi removida. O launcher liga direto no menu em qualquer reinício, e o POST roda ao tocar no título "ESP32-S3 MULTI-BOOT". Motivo: decisão do usuário (o commit não registra o porquê); o POST continuou disponível pelo título porque o guia de montagem depende dele. Por isso não existem mais `BootEntry`, `boot_entry_for` nem o teste `test_boot_entry`, e os itens do checklist abaixo que falam de senha não valem mais.

## Global Constraints

- Placa: ESP32-S3 N16R8, env `esp32-s3-devkitc-1`; tela ILI9341 em `setRotation(1)` = 320x240 paisagem.
- FT6336 no I2C compartilhado com PN532: SDA 8 / SCL 18, endereço **0x38** (PN532 0x24); INT **17**; RST **2**.
- `TOUCH_CS` (GPIO 4) e `-DTOUCH_CS=4` são removidos; TFT_eSPI não lê touch.
- Launcher fica em `ota_0` (label `app0`). "Sair" = `esp_ota_set_boot_partition(ota_0)` + `esp_restart()`.
- "Sair" no **canto inferior direito** em todo app.
- ~~`esp_reset_reason() == ESP_RST_SW` → direto a `STATE_LAUNCHER_MENU` (sem senha/POST); qualquer outro → senha + POST.~~ **Substituído (`d0ebd0e`):** sempre direto ao menu; POST ao tocar no título.
- GPS: `Serial1`, RX 44 / TX 43, 9600 baud, aberto no `setup()`; POST espera até **1500 ms** por sentença NMEA válida; rótulos exatos: `SEM DADOS`, `BUSCANDO SATS`, `FIX OK`; POST: `[OK]   GPS NMEA` / `[FAIL] GPS NO DATA`.
- Headers de lógica (`*_logic.h`) não podem incluir `Arduino.h` nem headers ESP-IDF.
- Sem dependências novas no firmware além das já presentes em `lib_deps`.

## Review Focus

1. **Dedo apoiado** no teclado de senha → um único dígito, não repetição (teste `test_tap_held_finger_single_tap`, Task 2).
2. **Dedo ainda na tela quando o launcher inicia** (vindo do "sair") → não pode virar toque no menu (teste `test_tap_finger_down_at_start_ignored`, Task 2).
3. **Valor bruto fora da faixa** do painel (ruído, x>239/y>319) → coordenada limitada à tela, sem índice inválido (teste `test_map_clamps_out_of_range`, Task 2).
4. **GPS desconectado durante o uso** → estado volta a `SEM DADOS` após 3 s sem sentenças (teste `test_gps_stale_becomes_no_data`, Task 5); também `millis()` dando a volta (teste `test_tap_millis_wraparound`, Task 2).
5. **Touch ausente/defeituoso** (FT6336 não responde) → launcher inicia mesmo assim, mostra `[FAIL] TOUCH FT6336` no POST e loga no Serial, sem travar (checklist de hardware, Task 6, item 7).

---

### Task 1: Base de testes nativos + controle de versão

**Files:**
- Create: `.gitignore`, `test/test_native_smoke/test_main.cpp`
- Modify: `platformio.ini` (adicionar `[env:native]`)

**Interfaces:**
- Produces: `pio test -e native` funcional; tests in `test/test_native_*/` compilados com `-Iinclude`.

- [x] **Step 1: `git init` na raiz do projeto e `.gitignore` com `.pio/`, `.vscode/`, `platformio.ini.bak`, `__pycache__/`.**
- [x] **Step 2: Instalar gcc para Windows:** `winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT`, abrir novo terminal. Run: `gcc --version` → Expected: versão impressa. (Se o usuário recusar a instalação, os testes rodam na placa com `pio test -e esp32-s3-devkitc-1` — anotar e seguir.)
- [x] **Step 3: Adicionar ao `platformio.ini`:**
```ini
[env:native]
platform = native
build_flags = -std=gnu++17 -Iinclude
test_build_src = no
```
e no env do ESP32: `test_ignore = test_native_*`.
- [x] **Step 4: Teste de fumaça** `test/test_native_smoke/test_main.cpp` com `TEST_ASSERT_EQUAL(2, 1 + 1)`. Run: `pio test -e native` → Expected: `1 Tests 0 Failures`.
- [x] **Step 5: Run `pio run -e esp32-s3-devkitc-1`** → Expected: `SUCCESS`.
- [x] **Step 6: Commit** `chore: base de testes nativos e git`.

---

### Task 2: Lógica de touch (mapeamento + detecção de toque)

**Files:**
- Create: `include/touch_logic.h`, `test/test_native_touch/test_main.cpp`

**Interfaces:**
- Produces:
  - `struct TouchPoint { uint16_t x; uint16_t y; };`
  - `TouchPoint touch_map(uint16_t rawX, uint16_t rawY, bool swapXY, bool invertX, bool invertY);` — painel nativo 240x320; com `swapXY` a saída é `(rawY, rawX)`; inverte em relação a 319 (x) / 239 (y); resultado sempre limitado a x∈[0,319], y∈[0,239].
  - `struct TapDetector { bool wasDown = true; uint32_t lastTapMs = 0; };` (`wasDown = true` por padrão: dedo já apoiado no início não conta).
  - `bool tap_update(TapDetector& d, bool down, uint32_t nowMs, uint32_t minIntervalMs = TAP_MIN_INTERVAL_MS);` — verdadeiro só na borda solto→apoiado e se `nowMs - lastTapMs >= minIntervalMs` (aritmética unsigned, segura com wraparound).
  - `constexpr uint32_t TAP_MIN_INTERVAL_MS = 150;`

- [x] **Step 1: Escrever testes:**
  - `test_map_swap_only`: `touch_map(10, 300, true, false, false)` → `{300, 10}`.
  - `test_map_swap_invert_y`: `touch_map(10, 300, true, false, true)` → `{300, 229}`.
  - `test_map_invert_x`: `touch_map(0, 0, true, true, false)` → `{319, 0}`.
  - `test_map_clamps_out_of_range`: `touch_map(500, 900, true, false, false)` → `{319, 239}`.
  - `test_tap_rising_edge`: novo detector; `tap_update(d,false,0)` falso; `tap_update(d,true,200)` verdadeiro.
  - `test_tap_held_finger_single_tap`: após o toque acima, `tap_update(d,true,t)` para t=250..2000 passo 50 → todos falsos.
  - `test_tap_finger_down_at_start_ignored`: novo detector; `tap_update(d,true,0)` e `(d,true,100)` → falsos; `(d,false,150)` falso; `(d,true,400)` verdadeiro.
  - `test_tap_min_interval`: toque em 1000, solta em 1050, apoia em 1100 → falso (<150 ms); solta, apoia em 1200 → verdadeiro.
  - `test_tap_millis_wraparound`: `lastTapMs = 0xFFFFFF00`, soltar, apoiar em `nowMs = 0x00000100` → verdadeiro.
- [x] **Step 2: Run `pio test -e native -f test_native_touch`** → Expected: FAIL (header inexistente).
- [x] **Step 3: Implementar `include/touch_logic.h`** (header-only, `<stdint.h>` apenas).
- [x] **Step 4: Run `pio test -e native -f test_native_touch`** → Expected: `9 Tests 0 Failures`.
- [x] **Step 5: Commit** `feat: logica de mapeamento e toque do FT6336`.

---

### Task 3: Driver FT6336 e troca do touch no launcher

**Files:**
- Create: `include/ft6336.h`
- Modify: `include/pinout_config.h` (remover `PIN_TOUCH_CS`; adicionar `PIN_TOUCH_RST 2`, `TOUCH_I2C_ADDR 0x38`; manter `PIN_TOUCH_IRQ 17`), `platformio.ini` (remover `-DTOUCH_CS=4`), `src/main.cpp:57-100,350-354,400-410`

**Interfaces:**
- Consumes: `touch_map`, `TapDetector`, `tap_update` (Task 2).
- Produces:
  - `bool ft6336_begin(TwoWire& wire, int8_t rstPin);` — pulso RST (LOW 10 ms, HIGH, espera 300 ms), lê reg `0xA3` (chip ID); retorna `true` se o I2C respondeu em 0x38.
  - `bool ft6336_read(uint16_t* x, uint16_t* y);` — lê `0x02` (TD_STATUS, `& 0x0F`); se 1–2 toques lê `0x03..0x06` (`x = ((b0&0x0F)<<8)|b1`, `y = ((b2&0x0F)<<8)|b3`) e aplica `touch_map`; `false` sem toque ou erro I2C.
  - `bool ft6336_tap(uint16_t* x, uint16_t* y);` — `ft6336_read` + `tap_update(…, millis())`; verdadeiro uma vez por toque.
  - Macros com `#ifndef`: `FT6336_SWAP_XY 1`, `FT6336_INVERT_X 0`, `FT6336_INVERT_Y 1` (valores iniciais; calibrados na Task 6).
  - Sob `#ifdef TOUCH_DEBUG`: `Serial.printf("[touch] raw=%u,%u -> %u,%u\n", …)` a cada toque.
- Diretriz: `ft6336.h` não usa `Wire.begin` (o `setup()` já chama); só usa o `TwoWire&` recebido.

- [x] **Step 1: Criar `include/ft6336.h`** com as assinaturas acima.
- [x] **Step 2: Atualizar `pinout_config.h` e `platformio.ini`.**
- [x] **Step 3: Em `src/main.cpp`:** remover `pinMode/digitalWrite(PIN_TOUCH_CS…)`; chamar `ft6336_begin(Wire, PIN_TOUCH_RST)` após `Wire.begin` e guardar em `hwStatus.touch` (novo campo `bool touch`); trocar os três `tft.getTouch` por `ft6336_tap` (no `loop()`, no modal (i) — que espera um toque —, e no Geo).
- [x] **Step 4: Run `pio run -e esp32-s3-devkitc-1`** → Expected: `SUCCESS`, e `grep -n "getTouch" src/main.cpp` sem resultados.
- [x] **Step 5: Run `pio test -e native`** → Expected: todos passam.
- [x] **Step 6: Commit** `feat: driver FT6336 substitui touch do TFT_eSPI`.

---

### Task 4: Botão "sair" reutilizável + volta direta ao menu

> **Substituído em parte (`d0ebd0e`):** `BootEntry`/`boot_entry_for` e o teste `test_boot_entry` foram removidos junto com a tela de senha. O "sair" também mudou depois: virou toque longo (~1 s, `EXIT_HOLD_MS`) no canto inferior direito ou botão físico GPIO 4 (`EXIT_BUTTON_PIN`, `launcher_exit_button_hold`).

**Files:**
- Create: `include/exit_logic.h`, `include/launcher_exit.h`, `test/test_native_exit/test_main.cpp`
- Modify: `src/main.cpp` (`setup()`, `runGeoRuViewApp()`)

**Interfaces:**
- Produces:
  - `exit_logic.h`: `constexpr int16_t EXIT_BTN_X = 272, EXIT_BTN_Y = 218, EXIT_BTN_W = 44, EXIT_BTN_H = 18, EXIT_HIT_PAD = 6;` `bool exit_hit(uint16_t x, uint16_t y);` (retângulo do botão expandido por `EXIT_HIT_PAD`, limitado à tela) e `enum class BootEntry { LockScreen, LauncherMenu };` `BootEntry boot_entry_for(bool isSoftwareReset);`
  - `launcher_exit.h`: `typedef void (*ExitDrawFn)(int16_t x, int16_t y, int16_t w, int16_t h, const char* label);` `void launcher_exit_draw(ExitDrawFn fn);` (passa retângulo e rótulo `"sair"`), `bool launcher_exit_check(uint16_t x, uint16_t y);` (se `exit_hit`, chama `launcher_exit_reboot()`; senão `false`), `void launcher_exit_reboot();` (busca `ESP_PARTITION_SUBTYPE_APP_OTA_0`; se encontrada, define boot e `esp_restart()`; se não, `Serial.println("[exit] ota_0 nao encontrada")` e retorna). Inclui só `exit_logic.h`, `esp_ota_ops.h`, `esp_partition.h`, `esp_system.h` — **nada de TFT_eSPI**.

- [x] **Step 1: Escrever testes:**
  - `test_exit_hit_center`: `exit_hit(294, 227)` → true.
  - `test_exit_hit_padding`: `exit_hit(267, 213)` → true; `exit_hit(265, 227)` → false.
  - `test_exit_hit_corner_extreme`: `exit_hit(319, 239)` → true.
  - `test_exit_miss_far`: `exit_hit(160, 120)` e `exit_hit(10, 230)` → false.
  - `test_boot_entry`: `boot_entry_for(true)` → `LauncherMenu`; `boot_entry_for(false)` → `LockScreen`.
- [x] **Step 2: Run `pio test -e native -f test_native_exit`** → Expected: FAIL.
- [x] **Step 3: Implementar `exit_logic.h`; Run** → Expected: `5 Tests 0 Failures`.
- [x] **Step 4: Implementar `launcher_exit.h`.**
- [x] **Step 5: Em `main.cpp`:** no `setup()`, `currentState` = resultado de `boot_entry_for(esp_reset_reason() == ESP_RST_SW)` (menu → desenha o menu em vez da tela de senha). No Geo, remover o `< MENU` esquerdo; desenhar o botão via `launcher_exit_draw` com um `ExitDrawFn` que usa `tft.drawRect` + `drawString` centralizado; no toque, `exit_hit` → `currentState = STATE_LAUNCHER_MENU` (sem reiniciar).
- [x] **Step 6: Run `pio run -e esp32-s3-devkitc-1` e `pio test -e native`** → Expected: `SUCCESS` e todos os testes passam.
- [x] **Step 7: Commit** `feat: botao sair reutilizavel e volta direta ao menu`.

---

### Task 5: GPS básico funcionando

**Files:**
- Create: `include/gps_logic.h`, `test/test_native_gps/test_main.cpp`
- Modify: `src/main.cpp` (`setup()`, `loop()`, `runHardwareDiagnostics()`, `runGeoRuViewApp()`)

**Interfaces:**
- Produces:
  - `enum class GpsState { NoData, Searching, Fix };`
  - `GpsState gps_state(uint32_t sentencesOk, uint32_t msSinceLastSentence, bool locationValid, uint32_t locationAgeMs);` — `NoData` se `sentencesOk == 0` ou `msSinceLastSentence > GPS_STALE_MS`; `Fix` se `locationValid && locationAgeMs <= GPS_STALE_MS`; senão `Searching`.
  - `const char* gps_state_label(GpsState s);` → `"SEM DADOS"`, `"BUSCANDO SATS"`, `"FIX OK"`.
  - `constexpr uint32_t GPS_STALE_MS = 3000, GPS_POST_WINDOW_MS = 1500;`
  - Em `main.cpp`: `TinyGPSPlus gps;` `uint32_t gpsLastSentenceMs;` `void gpsPoll();` — consome todo `Serial1.available()` em `gps.encode`, atualiza `gpsLastSentenceMs` quando `gps.passedChecksum()` aumenta. Chamada no início de cada `loop()` e dentro do laço do Geo.

- [x] **Step 1: Escrever testes:**
  - `test_gps_no_sentences`: `gps_state(0, 0, false, 0)` → `NoData`.
  - `test_gps_searching`: `gps_state(5, 500, false, 0)` → `Searching`.
  - `test_gps_fix`: `gps_state(5, 500, true, 800)` → `Fix`.
  - `test_gps_stale_becomes_no_data`: `gps_state(50, 3001, true, 800)` → `NoData`.
  - `test_gps_old_location_is_searching`: `gps_state(50, 200, true, 5000)` → `Searching`.
  - `test_gps_labels`: os três rótulos exatos.
- [x] **Step 2: Run `pio test -e native -f test_native_gps`** → Expected: FAIL.
- [x] **Step 3: Implementar `gps_logic.h`; Run** → Expected: `6 Tests 0 Failures`.
- [x] **Step 4: Em `main.cpp`:** `#include <TinyGPSPlus.h>`; mover `Serial1.begin(9600, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX)` para o `setup()`; POST: chama `gpsPoll()` em laço até `GPS_POST_WINDOW_MS`, sucesso se `passedChecksum()` aumentou → `[OK]   GPS NMEA` (verde) / `[FAIL] GPS NO DATA` (vermelho). Adicionar também linha de touch no POST: `[OK]   TOUCH FT6336` / `[FAIL] TOUCH FT6336` a partir de `hwStatus.touch`.
- [x] **Step 5: Tela do Geo:** remover `"GPS: NEO-M8N ACTIVE | SD MAP READY"`; a cada ~1000 ms limpar só a faixa de texto (`fillRect`) e escrever: linha 1 `GPS: <rótulo>   SATS: <n>   <HH:MM:SS> UTC`; linha 2 `LAT <%.6f>   LON <%.6f>` (ou `LAT --   LON --` sem fix). Hora/sats vêm de `gps.time` / `gps.satellites` quando `isValid()`, senão `--`.
- [x] **Step 6: Run `pio run -e esp32-s3-devkitc-1` e `pio test -e native`** → Expected: `SUCCESS` e todos passam.
- [x] **Step 7: Commit** `feat: GPS NEO-M8N real no POST e na tela Geo`.

---

### Task 6: Validação no aparelho + documentação

**Files:**
- Modify: `README.md`, `documenta_o_master_esp32_s3_multi_boot_cyber_deck.md`, `include/ft6336.h` (só valores de calibração, se necessário)

> **Passos 1 a 3 movidos para `docs/checklist-primeira-ligacao.md`**, que junta tudo o que falta testar no aparelho. Os itens 2, 6 e 7 abaixo (senha `1337`, RST → senha + POST, aviso na tela de senha) foram substituídos com a remoção da senha; o aviso de touch ausente aparece hoje no rodapé do menu.

- [ ] **Step 1: Gravar com `-DTOUCH_DEBUG`** (`pio run -e esp32-s3-devkitc-1 -t upload`, depois `pio device monitor`).
- [ ] **Step 2: Checklist no hardware** (registrar resultado de cada item):
  1. Tocar cantos sup-esq e inf-dir: log `->` ≈ `(0,0)` e `(319,239)`. Se não, ajustar `FT6336_SWAP_XY/INVERT_X/INVERT_Y` e regravar.
  2. Senha `1337`: cada toque = um dígito; dedo apoiado não repete.
  3. POST mostra linhas de touch e GPS coerentes com o hardware.
  4. Menu → Geo → tocar "sair" (canto inf-dir) → volta ao menu sem reiniciar.
  5. Geo perto de janela: `BUSCANDO SATS` e, com fix, `FIX OK` + lat/lon; desconectar TX do GPS → `SEM DADOS` em ~3 s.
  6. Pressionar o botão RST da DevKit → senha + POST. Chamar `launcher_exit_reboot()` (temporariamente ligado a um toque longo no menu, removido depois) → volta direto ao menu.
  7. Desconectar o FT6336 e ligar → launcher inicia sem travar, a tela de senha mostra o aviso vermelho "TOUCH FT6336 NAO RESPONDE" e o Serial loga `[touch] FT6336 sem resposta`.
  8. Se travar em `tft.init()` (reboot em loop), adicionar `-DUSE_HSPI_PORT=1` em `build_flags`.
  9. Tocar BRUCE com a partição `app1` vazia → mensagem "PARTITION EMPTY!" (sem reiniciar).
  10. Toques rápidos e leves no teclado de senha → todos registram (se algum se perder, ler o touch pelo `CTP_INT`).
  11. POST com CC1101 e NRF24 ligados → `[OK]` nos dois; tirar o CS de um deles → `[FAIL] NAO RESPONDE`.
  12. Geo com fix → REC → andar um pouco → PARAR → HIST mostra o arquivo `[GEO]`; abrir mostra pontos, distância e o desenho. Conferir o `.csv` no PC.
  13. Desligar pela chave durante o REC → religar → o arquivo continua legível no HIST (perde no máximo ~5 s).
  14. Gravar um wardrive no Marauder → voltar pelo "sair" → HIST mostra o arquivo `[WIG]` (anotar a pasta e o nome reais).
- [ ] **Step 3: Remover `-DTOUCH_DEBUG`, gravar a calibração final.**
- [x] **Step 4: Atualizar README e doc master:** touch capacitivo FT6336 (I2C 0x38, pinos), ordem real das partições (`app1` Bruce, `app2` Ghost, `app3` Marauder — conforme `main.cpp`), launcher em `ota_0` (não `factory`), "sair" + `launcher_exit.h`, GPS básico, como rodar `pio test -e native`.
- [x] **Step 5: Commit** `docs: touch capacitivo, sair e GPS`.
