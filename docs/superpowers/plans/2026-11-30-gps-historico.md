# Rodada 2 (GPS gravação, histórico, POST RF, acabamento) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans. Steps use checkbox (`- [ ]`) syntax.

**Goal:** Gravar varreduras do GPS no SD, mostrar histórico, testar CC1101/NRF24 de verdade no POST e fechar os minors da rodada 1.

**Architecture:** Lógica pura em headers `include/*_logic.h`/`geo_log.h` (testada no PC com `pio test -e native`); I/O (SD, SPI, TFT, touch) em `src/main.cpp`, verificado por `pio run`. Script Python com `unittest`.

**Tech Stack:** PlatformIO, Arduino-ESP32 (3.x na época; hoje o launcher fixa `platform = espressif32@9.0.0`, core 4.0.0), TFT_eSPI, TinyGPSPlus, SD, Unity; Python 3.

**Spec:** `docs/superpowers/specs/2026-11-30-gps-historico-design.md`

> **Estado em 2026-12-04:** Tasks 1 a 7 feitas, código na `main`. O que falta é só no aparelho e está em `docs/checklist-primeira-ligacao.md` (REC, HIST, POST de RF, gravação das partições).

## Global Constraints
- Testes nativos: `pio test -e native -f <suite>`; build: `pio run -e esp32-s3-devkitc-1`. No Windows o `pio` fica em `~/.platformio/penv/Scripts/pio.exe`. (Na época os testes rodavam no Kali por `.superpowers/kali-test.sh` e `env.sh`; não se usam mais.)
- Headers de lógica só com `<stdint.h>`, `<string.h>`, `<stdio.h>`, `<stdlib.h>`, `<math.h>`.
- Tela 320x240 (rotação 1). Botão "sair" fixo em (272,218,44,18).
- Commits terminam com `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Review Focus
- Arquivo de log com energia cortada no meio (linha parcial) não pode quebrar o histórico.
- Linhas CSV com SSID contendo vírgula ou aspas (WiGLE) não podem deslocar lat/lon.
- Trajeto com um único ponto ou todos os pontos iguais (bbox de tamanho zero) no desenho.
- Lat/lon 0,0 ou inválidos em linhas WiGLE (sem fix) não devem entrar no desenho.
- Imagem .bin maior que a partição ou de outro chip deve ser recusada pelo script.

---

### Task 1: Touch robusto (erro I2C, toque guardado, leitura em rajada)
**Files:** Modify `include/touch_logic.h`, `include/ft6336.h`, `include/pinout_config.h`, `platformio.ini`; Test `test/test_native_touch/test_main.cpp`
**Produces:**
- `enum class TouchSample { Up, Down, Error };`
- `bool tap_update_sample(TapDetector&, TouchSample, uint32_t nowMs)` — `Error` não altera o detector e retorna falso; demais = `tap_update`.
- `struct TapLatch { bool pending=false; uint16_t x=0, y=0; }`; `void latch_put(TapLatch&, uint16_t x, uint16_t y)` (guarda o primeiro, ignora os seguintes até ser lido); `bool latch_take(TapLatch&, uint16_t* x, uint16_t* y)`.
- `TouchSample ft6336_sample(uint16_t*, uint16_t*)` (uma leitura de 5 bytes a partir de 0x02); `ft6336_read` = `sample==Down`.
- [x] Testes: `test_sample_error_keeps_state` (Down@0? detector novo: Up@0, Down@200 → true; Error@260 → false; Down@300 → false), `test_sample_error_then_up_then_down` (… Error, Up@400, Down@600 → true), `test_latch_keeps_first` (put(1,2), put(3,4), take → true,1,2; take → false).
- [x] RED → implementar → GREEN (`-f test_native_touch`); remover `TOUCH_I2C_ADDR` e `-DSPI_TOUCH_FREQUENCY`; `pio run` SUCCESS; commit.

### Task 2: GPS na tela e esperas que leem o GPS
**Files:** Modify `include/gps_logic.h`, `src/main.cpp`; Test `test/test_native_gps/test_main.cpp`
**Produces:** `void gps_status_line(char* out, size_t n, GpsState st, bool satsValid, uint32_t sats, bool timeValid, uint8_t h, uint8_t m, uint8_t s)` → `"GPS: <label>   SATS: <n|-->   <hh:mm:ss|--:--:--> UTC"`; com `NoData` sempre `--`.
- [x] Testes: `test_status_line_fix` (Fix, 7 sats, 12:03:09 → `"GPS: FIX OK   SATS: 7   12:03:09 UTC"`), `test_status_line_no_data_hides_stale` (NoData, valid 7, 12:03:09 → `"GPS: SEM DADOS   SATS: --   --:--:-- UTC"`), `test_status_line_searching_no_time`.
- [x] RED → GREEN. Em `main.cpp`: `void idle(uint32_t ms)` (lê GPS + touch guardando toque no `TapLatch`) substitui todos os `delay` de espera; `takeTap()` usa latch e depois `ft6336_sample`; faixa do GPS redesenha as linhas da grade em y 18..44. `pio run` SUCCESS; commit.

### Task 3: POST real de CC1101 e NRF24
**Files:** Create `include/rf_check.h`, `test/test_native_rf/test_main.cpp`; Modify `src/main.cpp`
**Produces:** `enum class ChipCheck { Ok, Absent, Unexpected };` `ChipCheck cc1101_check(uint8_t version)` (0x14/0x04/0x07/0x17 → Ok; 0x00/0xFF → Absent; resto Unexpected); `ChipCheck nrf24_check(uint8_t setupAw)` (1..3 → Ok; 0x00/0xFF → Absent; resto Unexpected); constantes `CC1101_READ_VERSION=0xF1`, `NRF24_READ_SETUP_AW=0x03`.
- [x] Testes: `test_cc1101_ok_values`, `test_cc1101_absent`, `test_cc1101_unexpected`, `test_nrf24_ok_values`, `test_nrf24_absent`, `test_nrf24_unexpected` (0x04, 0x80).
- [x] RED → GREEN; `main.cpp` lê por SPI (4 MHz, modo 0) e mostra OK/FAIL/WARN; `pio run`; commit.

### Task 4: Gravação do trajeto (REC)
**Files:** Create `include/geo_log.h`, `test/test_native_geolog/test_main.cpp`; Modify `include/exit_logic.h`, `src/main.cpp`
**Produces:**
- `bool rect_hit(uint16_t x, uint16_t y, int16_t rx, int16_t ry, int16_t rw, int16_t rh, int16_t pad)`; `exit_hit` passa a usar.
- `GEO_LOG_DIR "/geo"`, `GEO_LOG_HEADER "utc,lat,lon,alt_m,sats,hdop"`, `GEO_LOG_FLUSH_MS 5000`, `GEO_LOG_PERIOD_MS 1000`.
- `void geo_log_filename(char*, size_t, bool timeValid, uint16_t Y, uint8_t M, uint8_t D, uint8_t h, uint8_t m, uint8_t s, uint16_t seq)` → `/geo/20261130_143205.csv` ou `/geo/semhora_0007.csv`.
- `void geo_log_line(char*, size_t, uint8_t h, uint8_t m, uint8_t s, double lat, double lon, double altM, uint32_t sats, double hdop)` → `14:32:05,-23.550520,-46.633308,760.0,8,1.2`.
- `double geo_distance_m(double lat1, double lon1, double lat2, double lon2)` (haversine, R=6371000).
- [x] Testes: nomes com/sem hora, linha formatada, distância 0 para mesmo ponto, ~111195 m para 1° de latitude (±1 m), `rect_hit` dentro/fora/padding.
- [x] RED → GREEN; `main.cpp`: botões REC (4,218) e HIST (56,218) na tela Geo; gravação 1 Hz com fix, `flush` a cada 5 s, fecha ao sair; `pio run`; commit.

### Task 5: Histórico
**Files:** Create `include/history_logic.h`, `test/test_native_history/test_main.cpp`; Modify `src/main.cpp`
**Produces:**
- `enum class LogKind { None, GeoTrack, Wigle };` `LogKind history_classify(const char* name, const char* firstLine)` (só `.csv`/`.log`; 1ª linha começa com `utc,lat,lon` → GeoTrack; começa com `WigleWifi` ou nome base começa com `wardrive` → Wigle).
- `bool csv_field(const char* line, int idx, char* out, size_t n)` — respeita aspas (`"a,b"` é um campo, `""` vira `"`).
- `bool history_point(LogKind, const char* line, double* lat, double* lon)` — GeoTrack: campos 1,2; Wigle: campos 6,7; falso para cabeçalho, linha incompleta, não numérico ou (0,0).
- `struct GeoBox { double minLat, maxLat, minLon, maxLon; bool any; };` `void box_add(GeoBox&, double lat, double lon)`; `bool box_to_screen(const GeoBox&, double lat, double lon, int16_t rx, int16_t ry, int16_t rw, int16_t rh, int16_t* px, int16_t* py)` — mantém proporção (lon escalada por cos(lat média)), caixa degenerada → centro.
- [x] Testes: classificação (geo, wigle por cabeçalho, wigle por nome, .pcap → None, csv qualquer → None), `csv_field` com aspas e vírgula, `history_point` geo/wigle/cabeçalho/linha cortada/(0,0), `box_to_screen` cantos e ponto único → centro.
- [x] RED → GREEN; `main.cpp`: `STATE_HISTORY` (lista ordenada desc por nome, setas ▲▼, toque abre detalhe com contagem, início/fim, distância, desenho); "sair" volta à tela Geo; `pio run`; commit.

### Task 6: Script de gravação dos firmwares
**Files:** Create `tools/flash_firmwares.py`, `tools/test_flash_firmwares.py`
**Produces:** `parse_partitions(text) -> dict[label] = (offset, size)`; `extract_app(data: bytes) -> bytes` (merged → fatia de 0x10000; app puro → igual); `check_image(data, size) -> None` (levanta `ValueError` se 1º byte ≠ 0xE9, chip id (bytes 12-13 LE) ≠ 9, ou maior que a partição); CLI `--port --bruce --ghost --marauder [--dry-run]` monta `esptool --chip esp32s3 write_flash <off> <arquivo>` (app1=Bruce, app2=Ghost, app3=Marauder).
- [x] Testes `cd tools && python -m unittest test_flash_firmwares`: partições do CSV real, merged extraído, chip errado recusado, tamanho excedido recusado, dry-run monta os offsets da tabela atual: `app1` 0x190000, `app2` 0x5D0000, `app3` 0x9D0000. (Os offsets 0x510000/0x890000 eram da tabela anterior, trocada quando o Bruce cresceu e o Ghost ganhou 4 MB.)
- [x] RED → GREEN; commit.

### Task 7: Documentação
- [x] README + doc master: gravação/histórico, POST real, script; plano Task 6 da rodada 1 recebe itens de checklist para REC/HIST/RF. Commit.
