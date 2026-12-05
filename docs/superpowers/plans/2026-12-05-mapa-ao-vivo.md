# Mapa ao vivo (fases 3 e 4): plano de implementação

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A tela Geo ganha o botão `MAPA`. Ele abre o mapa da Grande SP centrado no GPS, com:
- a seta de rumo e o trajeto do REC;
- as redes antigas dos arquivos WiGLE num raio de 3 km;
- as redes que o Wi-Fi do launcher capta agora, gravadas no SD em formato WiGLE quando o REC está ligado.

**Architecture:**
- A lógica pura entra nos headers, com testes:
  - `map_logic.h`: raio em pixels, seta e trajeto em anel;
  - `wigle_writer.h` (novo): linha e cabeçalho WiGLE, nome do arquivo e tabela de redes ao vivo.
- O desenho do mapa da fase 2 é dividido em partes reaproveitáveis: quadrados, pontos, quadro de informação e barras. A tela ao vivo (`runLiveMap`) usa as mesmas partes.
- O Wi-Fi só liga dentro da tela ao vivo. A varredura é assíncrona e não bloqueia o desenho.

**Tech Stack:** Arduino/ESP32-S3 (PlatformIO, `espressif32@9.0.0`), TFT_eSPI (sprite de 16 bpp), `WiFi.h` do core, TinyGPSPlus, testes nativos Unity.

**Spec:** `docs/superpowers/specs/2026-12-04-mapa-offline-design.md`, seção 7 ("Ao vivo (Geo)" e joystick) e seção 8 (fases 3 e 4).

## Global Constraints

- **Botões:**
  - Tela Geo: `MAPA` em x=184 (`MAP_BTN_X`), entre o RADAR (124) e o sair (272).
  - Mapa ao vivo: `+` em 4, `-` em 64, `REC`/`PARAR` em 124, `CENTRO` em 184 e `sair` em 272, todos em y=218. O espaço de 60 px evita que as áreas de toque se sobreponham (`EXIT_HIT_PAD` = 6), como na tela Geo.
- **Abertura e seguir o GPS:**
  - A tela abre no zoom 16 e segue o GPS.
  - Arrastar (dedo ou setas) solta o "seguir". `CENTRO` volta a seguir.
  - Sem fix: "SEM FIX" na barra; o mapa fica na última posição conhecida ou no centro de SP (lon -46,6333, lat -23,5505).
- **Seta do GPS:** segue o rumo acima de 3 km/h (`LIVE_ARROW_KMH`). Abaixo disso, vira um círculo.
- **Trajeto:** os últimos 5.000 pontos (`LIVE_TRAIL_MAX`), 1 por segundo com fix e REC ligado, numa lista na PSRAM.
- **Redes antigas (a):**
  - Raio de 3.000 m (`LIVE_OLD_RADIUS_M`), no máximo 50.000 pontos (`LIVE_MAX_OLD`).
  - Carregadas no 1º fix, com barra de progresso e cancelamento pelo "sair"/RST.
  - Recarregadas quando a posição se afasta mais de 1.500 m do centro da última carga.
  - Arquivos `ghost*.csv` continuam fora (regra do `CLAUDE.md`).
- **Redes ao vivo (b):**
  - `WiFi.scanNetworks(true, true)` (assíncrona, com as ocultas) a cada 5 s (`LIVE_SCAN_MS`). Varredura ativa, como os apps WiGLE.
  - Modo estação, sem conectar a nada.
  - `WiFi.mode(WIFI_OFF)` em **toda** saída da tela.
  - No máximo 2.000 redes na tabela (`LIVE_MAX_NETS`). Uma rede repetida atualiza o RSSI e a posição só se o sinal estiver mais forte.
- **Gravação:** com o REC ligado e fix, cada rede de cada varredura vira uma linha WiGLE 1.4 em `/geo/wifi_AAAAMMDD_HHMMSS.csv` (hora UTC). O arquivo abre no 1º registro, faz flush a cada 5 s e fecha quando o REC para ou quando sai da tela.
- **Sistema leve:**
  - PSRAM só enquanto a tela está aberta, liberada ao sair.
  - Nada de alocação no laço.
  - Medir RAM e flash depois do Wi-Fi e registrar no `CLAUDE.md`. A meta do spec é o launcher abaixo de ~1 MB, numa partição de 1,5 MB.
- **Laço:** o mapa ao vivo não chama `idle()`. Ele chama `gpsPoll()` e `geoRecTick()`. Durante a carga das redes antigas, só `gpsPoll()`: o REC pausa, como no Histórico.
- **Comandos:**
  - testes: `~/.platformio/penv/Scripts/pio.exe test -e native`;
  - build: `~/.platformio/penv/Scripts/pio.exe run -e esp32-s3-devkitc-1`.
- Um commit por tarefa, nesta branch (`spec/mapa-offline`).

## Review Focus

1. **Abrir sem fix e o fix chegar depois:** a tela mostra "SEM FIX" sem travar. No 1º fix, carrega as redes antigas e centraliza. Coberto por: a lógica de carga no 1º fix (Task 4), verificada no aparelho. `test_radius_px` (Task 1) fixa o raio.
2. **Sair da tela por qualquer caminho deixa o Wi-Fi desligado e o arquivo WiGLE fechado.** Os caminhos são "sair", RST, LFT no modo botões e cancelar a carga. Coberto por: uma única função `liveExit()`, chamada por todos (Task 5); revisar no diff.
3. **SSID com vírgula, aspas ou vazio na linha gravada:** o arquivo reabre certo no Histórico. Testes: `test_wigle_line_virgula_aspas` e `test_wigle_line_roundtrip_historico` (Task 2).
4. **Tabela de redes ao vivo cheia:** as redes novas são ignoradas e as já vistas continuam atualizando. Teste: `test_live_upsert_cheia` (Task 2).
5. **REC ligado no mapa ao vivo e volta à Geo:** a gravação continua e a Geo mostra "PARAR". Coberto por: `drawGeoScreen()` depois de `runLiveMap` (Task 4); verificar no aparelho.

---

### Task 1: raio, seta e trajeto (lógica pura)

**Files:**
- Modify: `include/map_logic.h` (acrescentar)
- Test: `test/test_native_map/test_main.cpp` (acrescentar)

**Interfaces:**
- Produces:

  ```cpp
  int32_t map_radius_px17(double lat, double meters);   // metros -> pixels do zoom 17 nessa latitude (floor)
  void map_arrow(int16_t cx, int16_t cy, double courseDeg, int16_t len, int16_t* xs, int16_t* ys); // 3 vertices; [0] = ponta
  struct MapTrail {                                        // anel sobre um buffer externo de 2*cap int32
      int32_t* xy = nullptr; int cap = 0, head = 0, n = 0;
      void push(int32_t x17, int32_t y17);                 // cheio: sobrescreve o mais antigo
      void get(int i, int32_t* x17, int32_t* y17) const;   // i = 0 e o mais antigo
  };
  ```

  - Na ponta da seta, o rumo 0 aponta para cima e o rumo 90 para a direita: `(cx + round(len·sin), cy - round(len·cos))`.
  - A base é feita de dois pontos a ±140° do rumo, com comprimento `len*0.6`.

- [ ] **Step 1: Write the failing tests**

```cpp
void test_radius_px() {        // -23.55: 1,0949 m/px -> 3000 m = 2740 px; 1500 m = 1370 px
    TEST_ASSERT_INT32_WITHIN(1, 2740, map_radius_px17(-23.55, 3000));
    TEST_ASSERT_INT32_WITHIN(1, 1370, map_radius_px17(-23.55, 1500)); }
void test_arrow_ponta() {      // centro (100,100), len 20: rumo 0 -> (100,80); 90 -> (120,100); 180 -> (100,120); 45 -> (114,86)
void test_arrow_base_simetrica() { // rumo 0: xs[1] + xs[2] == 200 e ys[1] == ys[2] > 100
void test_trail_ordem() {      // cap 5, push (1,1) (2,2) (3,3): n 3, get(0) = (1,1), get(2) = (3,3)
void test_trail_cheio() {      // cap 3, push 1..5: n 3, get(0) = (3,3), get(2) = (5,5)
```

- [ ] **Step 2: Run the tests to verify they fail**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native -f test_native_map`
  - Expected: erro de compilação com `map_radius_px17` / `map_arrow` / `MapTrail` não declarados.
- [ ] **Step 3: Implement** em `map_logic.h`.
  - Raio: `meters / (40075016.686 * cos(lat) / 2^25)`.
- [ ] **Step 4: Run the tests to verify they pass**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native`
  - Expected: todos passam.
- [ ] **Step 5: Commit**: `feat: raio, seta e trajeto do mapa ao vivo`.

---

### Task 2: gravação WiGLE e tabela de redes ao vivo (lógica pura)

**Files:**
- Create: `include/wigle_writer.h`
- Test: `test/test_native_wigle/test_main.cpp`

**Interfaces:**
- Produces (`wigle_writer.h`, inclui `history_logic.h` só nos testes):

  ```cpp
  extern const char WIGLE_PRE_HEADER[];  // "WigleWifi-1.4,appRelease=1.0,model=CyberDeck,release=1.0,device=ESP32-S3,display=ILI9341,board=ESP32-S3,brand=CyberDeck"
  extern const char WIGLE_COL_HEADER[];  // "MAC,SSID,AuthMode,FirstSeen,Channel,RSSI,CurrentLatitude,CurrentLongitude,AltitudeMeters,AccuracyMeters,Type"
  const char* wigle_auth(uint8_t espAuthMode);  // 0 [OPEN] 1 [WEP] 2 [WPA-PSK] 3 [WPA2-PSK] 4 [WPA-WPA2-PSK] 5 [WPA2-EAP] 6 [WPA3-PSK] 7 [WPA2-WPA3-PSK] outro [UNKNOWN]
  void wigle_filename(char* out, size_t n, uint16_t Y, uint8_t M, uint8_t D, uint8_t h, uint8_t m, uint8_t s); // "/geo/wifi_20261205_143207.csv"
  void wigle_time(char* out, size_t n, uint16_t Y, uint8_t M, uint8_t D, uint8_t h, uint8_t m, uint8_t s);     // "2026-12-05 14:32:07"
  size_t wigle_line(char* out, size_t n, const uint8_t mac[6], const char* ssid, uint8_t auth, const char* firstSeen,
                    uint8_t ch, int rssi, double lat, double lon, double altM, double accM); // devolve strlen
  struct LiveNet { uint8_t mac[6]; int8_t rssi; uint8_t ch; uint8_t auth; char ssid[33]; int32_t x17, y17; };
  int live_upsert(LiveNet* t, int* n, int max, const uint8_t mac[6], const char* ssid, int8_t rssi,
                  uint8_t ch, uint8_t auth, int32_t x17, int32_t y17);  // indice; -1 = nova e tabela cheia
  ```

  - `wigle_line`:
    - MAC em maiúsculas, com `:`;
    - SSID entre aspas (com `"` interna dobrada) só quando tiver `,` ou `"`;
    - lat/lon com 6 casas, altitude e precisão com 1 casa;
    - termina em `,WIFI`, sem quebra de linha.
  - `live_upsert`: busca pelo MAC. Se a rede já existe, atualiza o canal sempre e o RSSI, a posição e o SSID só quando `rssi >` o guardado.

- [ ] **Step 1: Write the failing tests**

```cpp
void test_auth() {                       // 3 -> "[WPA2-PSK]"; 0 -> "[OPEN]"; 99 -> "[UNKNOWN]"
void test_filename_e_hora() {            // (2026,12,5,14,32,7) -> "/geo/wifi_20261205_143207.csv" e "2026-12-05 14:32:07"
void test_wigle_line_simples() {         // mac 3c:84:6a:9f:01:7e, "LabAudit_5G", auth 3, ch 6, -55, -23.5614, -46.6559, 812, 5
    // -> "3C:84:6A:9F:01:7E,LabAudit_5G,[WPA2-PSK],2026-12-05 14:32:07,6,-55,-23.561400,-46.655900,812.0,5.0,WIFI"
void test_wigle_line_virgula_aspas() {   // SSID: Cafe, "Bar" -> campo "\"Cafe, \"\"Bar\"\"\""; csv_field(linha, 1) devolve: Cafe, "Bar"
void test_wigle_line_roundtrip_historico() { // history_classify("/geo/wifi_x.csv", WIGLE_PRE_HEADER) == LogKind::Wigle;
    // cols de WIGLE_COL_HEADER; history_point da linha com SSID "a,b" -> lat/lon certos;
    // map_popup_wigle -> "a,b", "-55 dBm", MAC; SSID vazio -> "(oculta)"
void test_live_upsert_nova_e_mais_forte() { // nova -> 0, n 1; mesma -65 e mais fraca: posicao igual; -40 mais forte: posicao nova, rssi -40
void test_live_upsert_cheia() {          // max 2 com 2 redes: nova -> -1 e n 2; rede existente mais forte ainda atualiza
```

- [ ] **Step 2: Run the tests to verify they fail**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native -f test_native_wigle`
  - Expected: erro de compilação com `wigle_writer.h: No such file or directory`.
- [ ] **Step 3: Implement `wigle_writer.h`.**
- [ ] **Step 4: Run the tests to verify they pass**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native`
  - Expected: todos passam.
- [ ] **Step 5: Commit**: `feat: linha WiGLE e tabela de redes ao vivo`.

---

### Task 3: desenho do mapa em partes e ponto com o arquivo de origem

**Files:**
- Modify: `src/main.cpp` (seção "Mapa na analise")

**Interfaces:**
- Consumes: o que já existe da fase 2 (`mapDrawTiles`, `mapButton`, `mapPopup`, `mapPop`, `MapPoint`).
- Produces (usados nas Tasks 4 e 5):

  ```cpp
  struct MapPoint { int32_t x17, y17; uint32_t off; int8_t rssi; uint8_t file; uint8_t pad[2]; }; // file = indice em histList
  void mapDrawNets(const MapPoint* p, int n);         // quadrados 3x3 na cor do RSSI
  void mapDrawPopupAt(int16_t sx, int16_t sy);        // quadro com mapPop[0..2], ao lado de (sx, sy)
  void mapDrawTop(const char* title);                 // barra superior + badge REC
  void mapDrawFoot(const char* sum, bool credit);     // faixa do rodape (resumo + "(c) OpenStreetMap")
  bool mapReadPopup(const char* path, uint32_t off, LogKind kind, const HistCols& cols); // le a linha e preenche mapPop
  ```

- **Decisões:**
  - `mapDrawFrame` passa a chamar essas partes, sem mudar o que aparece.
  - O botão `-` da análise vai para x=64 (`MAP_ZOUT_X`). Hoje, em 52, a área de toque dele se sobrepõe à do `+`.

- [ ] **Step 1: Faça a refatoração**, mais `MAP_ZOUT_X = 64`.
- [ ] **Step 2: Build**
  - Run: `~/.platformio/penv/Scripts/pio.exe run -e esp32-s3-devkitc-1`
  - Expected: SUCCESS.
- [ ] **Step 3: Testes nativos**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native`
  - Expected: todos passam.
- [ ] **Step 4: Commit**: `refactor: desenho do mapa em partes reaproveitaveis; botao - sem sobrepor o +`.

---

### Task 4: mapa ao vivo com GPS, trajeto e redes antigas (fase 3)

**Files:**
- Modify: `src/main.cpp`:
  - botão `MAPA` na Geo (desenho, alvo do joystick e toque);
  - seção nova "Mapa ao vivo" com `runLiveMap()`.

**Interfaces:**
- Consumes:
  - Task 1: `map_radius_px17`, `map_arrow`, `MapTrail`;
  - Task 3: as partes do desenho;
  - Fase 2: `drag_update`, `joy_hold`, `map_*`.
- Produces (usados na Task 5): `void runLiveMap();` e `void liveExit();`, que libera tudo e é chamada em todas as saídas.

- **Tela Geo:**
  - `GEO_TARGETS` ganha `{MAP_BTN_X, ...}` antes do "sair" (5 alvos; `backIdx` 4, ou -1 com o REC ligado).
  - O toque no botão chama `runLiveMap()` e depois `drawGeoScreen()` e `tapLatch = TapLatch()`.

- **Alocação ao entrar** (`ps_malloc`; se falhar, mensagem "SEM MEMORIA" + `waitExitTap`):
  - redes antigas: `LIVE_MAX_OLD` `MapPoint`;
  - posições de tela: `mapSx`/`mapSy`, de `LIVE_MAX_OLD` cada;
  - trajeto: `2*LIVE_TRAIL_MAX` int32.

- **Seguir o GPS:**
  - Com fix e "seguir", o centro é a posição do GPS (`map_px17`). Redesenha quando ela muda ≥ 1 px no zoom atual e no máximo 1 vez por segundo.
  - O arraste e as setas desligam o "seguir". `CENTRO` religa e redesenha.

- **Seta:**
  - `map_arrow(sx, sy, gps.course.deg(), 10, ...)` com `fillTriangle` amarelo, quando `gps.speed.kmph() > LIVE_ARROW_KMH`.
  - Abaixo disso, `fillCircle` amarelo de raio 4.
  - Sem fix, não há marcador e a barra mostra "SEM FIX".

- **Trajeto:** a cada 1 s, com fix e `geoRec`, faz `push` da posição. É desenhado como linha vermelha `0xF800` por baixo das redes.

- **Redes antigas:**
  - `liveLoadOld(cx17, cy17, lat)`:
    - percorre `histList` (chama `scanHistory()` uma vez ao entrar), só os `LogKind::Wigle` sem nome `ghost*`;
    - lê linha a linha e guarda os pontos com `|dx|,|dy| <= map_radius_px17(lat, LIVE_OLD_RADIUS_M)`, com `file` = índice;
    - a barra de progresso fica sobre a tela, na posição y=110: "REDES ANTIGAS i/N";
    - cancelamento por `histScanTick` → `liveExit` e volta à Geo;
    - passou de `LIVE_MAX_OLD`: marca `PARCIAL`.
  - Carrega no 1º fix. Recarrega quando a posição se afasta mais de `map_radius_px17(lat, 1500)` do centro da última carga.

- **Toque e joystick:** como no `runMapView`.
  - Os botões são `+`, `-`, `REC`/`PARAR` (`geoRecStart`/`geoRecStop`), `CENTRO` e `sair`.
  - O toque num ponto antigo usa `mapReadPopup(histList[p.file].path, p.off, Wigle, cols do arquivo)`. Releia o cabeçalho do arquivo para as colunas: abra, leia até a linha `MAC,`, feche.

- **Barra superior:** `"AO VIVO  Z<z>  <n> REDES"`, mais `" SEM FIX"` e `" PARCIAL"` quando for o caso.
- **Rodapé:** lat/lon ou "--", mais `"(c) OpenStreetMap"`.

- [ ] **Step 1: Implemente** como descrito.
- [ ] **Step 2: Build e medição**
  - Run: `~/.platformio/penv/Scripts/pio.exe run -e esp32-s3-devkitc-1`
  - Expected: SUCCESS. Anote a RAM e a flash.
- [ ] **Step 3: Testes nativos**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native`
  - Expected: todos passam.
- [ ] **Step 4: Commit**: `feat: mapa ao vivo na Geo (seguir GPS, seta, trajeto e redes antigas no raio)`.

---

### Task 5: Wi-Fi ao vivo e gravação WiGLE (fase 4) e documentação

**Files:**
- Modify: `src/main.cpp` (`runLiveMap`, `liveExit`, seção nova "Wi-Fi ao vivo")
- Modify: `CLAUDE.md`:
  - **Arquitetura:** o mapa ao vivo e o Wi-Fi;
  - **Medições:** RAM e flash com o Wi-Fi e a PSRAM da tela;
  - **Pendências do aparelho:** os itens abaixo.
- Modify: `README.md`: o botão MAPA e o arquivo `/geo/wifi_*.csv`.

**Interfaces:**
- Consumes:
  - Task 2: `wigle_*` e `live_upsert`;
  - Task 4: `runLiveMap` e `liveExit`.

- **Varredura:**
  - Ao entrar: `WiFi.mode(WIFI_STA); WiFi.disconnect();`.
  - A cada `LIVE_SCAN_MS`: `WiFi.scanNetworks(true, true)`.
  - No laço: quando `WiFi.scanComplete() >= 0`, para cada rede `i` chama `live_upsert` com `WiFi.BSSID(i)`, `SSID(i)`, `RSSI(i)`, `channel(i)`, `encryptionType(i)` e a posição atual. Só com fix; sem fix, a varredura é descartada. Depois, `WiFi.scanDelete()`.
- **Desenho:** rede ao vivo é um quadrado 5x5 com contorno branco e miolo na cor do RSSI, por cima das antigas. O toque procura primeiro nas redes ao vivo; o quadro vem da memória (SSID, RSSI, MAC).
- **Gravação**, com `geoRec` e fix, para cada rede da varredura:
  - Abre o arquivo no 1º registro. O nome vem de `wigle_filename` com a hora UTC; existindo, acrescenta `_1`, `_2`…
  - Escreve `WIGLE_PRE_HEADER` e `WIGLE_COL_HEADER`, e depois `wigle_line`.
  - A precisão é `gps.hdop.hdop() * 5` m.
  - Flush a cada 5 s.
  - Fecha quando o REC para ou em `liveExit`.
  - Erro de escrita: fecha e mostra "ERRO WIFI LOG" no rodapé, sem parar o REC do trajeto.
- **`liveExit()`:** `WiFi.scanDelete(); WiFi.mode(WIFI_OFF);`, fecha o log WiGLE, libera a PSRAM e zera os contadores.
- **Barra superior:** `"AO VIVO Z<z> <antigas>+<ao vivo> REDES"`.

- [ ] **Step 1: Implemente** como descrito.
- [ ] **Step 2: Build e medição**
  - Run: `~/.platformio/penv/Scripts/pio.exe run -e esp32-s3-devkitc-1`
  - Expected: SUCCESS, com a flash abaixo de 1.572.864 B. Anote a RAM e a flash. Se a flash passar de ~1 MB, registre e avise a usuária: o spec estimou ~1 MB.
- [ ] **Step 3: Testes nativos**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native`
  - Expected: todos passam.
- [ ] **Step 4: Atualize o `CLAUDE.md` e o `README.md`.** As pendências do aparelho no `CLAUDE.md` são:
  - Wi-Fi junto com o SPI (tela + SD);
  - tempo de redesenho seguindo o GPS;
  - seta e rumo;
  - recarga das redes antigas;
  - arquivo `/geo/wifi_*.csv` aberto no Histórico e aceito pelo wigle.net;
  - consumo de bateria.
- [ ] **Step 5: Commit**: `feat: Wi-Fi ao vivo no mapa com gravacao WiGLE pelo REC`.
