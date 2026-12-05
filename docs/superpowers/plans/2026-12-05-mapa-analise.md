# Mapa na análise do Histórico (fase 2): plano de implementação

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** No Histórico, tocar num arquivo abre o mapa da Grande SP (lido do SD) com os pontos por cima. Tocar num ponto mostra SSID, sinal e MAC (ou hora e posição, num trajeto). Arrastar move o mapa, `+`/`-` mudam o zoom e o joystick também navega.

**Architecture:**
- **Lógica pura nos headers, com testes:**
  - `map_logic.h`: projeção em pixels do zoom 17, vista, recortes dos quadrados, ajuste, ponto mais próximo, texto do quadro de informação;
  - `line_reader.h`: o leitor de linhas, agora com a posição da linha no arquivo;
  - `touch_logic.h`: arraste;
  - `joystick_logic.h`: MID segurado.
- **No `main.cpp`:**
  - carrega os pontos do arquivo numa lista fixa na PSRAM, com x/y no zoom 17 e a posição da linha;
  - monta cada quadro no framebuffer `menuFb`: quadrados do SD, pontos e barras;
  - envia o quadro de uma vez.
- Sem PSRAM, o Histórico continua com o detalhe antigo.

**Tech Stack:** Arduino/ESP32-S3 (PlatformIO, `espressif32@9.0.0`), TFT_eSPI (sprite 16 bpp), testes nativos Unity.

**Spec:** `docs/superpowers/specs/2026-12-04-mapa-offline-design.md`, seções 6, 7 (desenho, pontos na memória, análise, joystick) e 8 (fase 2).

## Global Constraints

- **Quadrados no SD:** `/mapa/<z>/<x>/<y>.565`, 256x256, RGB565 big-endian (byte alto primeiro), 131.072 bytes. Zooms 12–17. Quadrado ausente: fundo preto com a grade da tela Geo.
- **Sistema leve:**
  - não carregar arquivo inteiro;
  - nada de alocação dentro do desenho;
  - buffer de linha fixo, de no máximo 640 bytes;
  - os pontos ficam numa lista alocada uma vez na PSRAM ao abrir e liberada ao sair;
  - medir RAM e flash e registrar no `CLAUDE.md`.
- **Limite de pontos:** 40.000 na análise (`MAP_MAX_POINTS`). Acima disso, o título mostra `PARCIAL`.
- **Toque:** raio de 10 px para tocar num ponto (`MAP_TAP_RADIUS`). Mais de 6 px de movimento vira arraste (`MAP_DRAG_PX`).
- **Joystick no mapa:**
  - as setas movem 1/4 da tela;
  - o MID mostra a rede sob a mira;
  - segurar o MID 600 ms (`MAP_HOLD_MS`) passa o cursor para os botões; segurar de novo volta a mover o mapa;
  - o RST volta.
- O crédito "(c) OpenStreetMap" aparece na tela do mapa (licença ODbL).
- Tela nova chama `focusSet` depois de desenhar (regra do `CLAUDE.md`). O laço do mapa **não** chama `idle()`, que consome o toque como "tap". Ele lê o touch com `ft6336_sample`, mas chama `gpsPoll()` e `geoRecTick()`, para o REC continuar gravando.
- **Comandos** (o `pio` não está no PATH):
  - testes: `~/.platformio/penv/Scripts/pio.exe test -e native`;
  - build: `~/.platformio/penv/Scripts/pio.exe run -e esp32-s3-devkitc-1`.
- Commits por tarefa, nesta branch (`spec/mapa-offline`): autorizado pela usuária ("pode commitar cada tarefa", como nos planos anteriores; confirmar no handoff).

## Review Focus

1. **Arquivo enorme**, com mais de 40.000 pontos: tem de abrir sem travar, mostrar os primeiros 40.000 e o título `PARCIAL`. O "sair" e o RST cancelam a leitura. Teste: `test_lineReader_offsets_longo` (Task 1) cobre a posição; o limite é verificado no aparelho.
2. **Arquivo sem nenhum ponto com posição** (WiGLE sem fix): a tela abre no centro da Grande SP, no zoom 12, com o aviso "SEM PONTOS COM POSICAO". Não pode haver divisão por zero no ajuste. Teste: `test_fit_sem_pontos` (Task 1).
3. **Ponto fora da área do mapa** (coleta no interior): a vista ajusta para lá e os quadrados ausentes aparecem pretos com a grade, sem erro. Teste: `test_blits_canto_negativo` (Task 1), com uma vista perto da origem.
4. **SSID com vírgula e SSID vazio** no quadro de informação: os campos certos e "(oculta)". Testes: `test_popup_wigle_ssid_virgula` e `test_popup_wigle_oculta` (Task 1).
5. **Um toque rápido no `+` logo depois de arrastar:** não pode virar arraste nem toque duplo. Teste: `test_drag_tap_depois_de_arraste` (Task 2).

---

### Task 1: lógica do mapa e leitor de linhas com posição

**Files:**
- Create: `include/map_logic.h`
- Create: `include/line_reader.h`
- Test: `test/test_native_map/test_main.cpp`

**Interfaces:**
- Produces, em `map_logic.h` (inclui `history_logic.h`):

  ```cpp
  constexpr uint8_t MAP_ZMIN = 12, MAP_ZMAX = 17;
  constexpr int MAP_MAX_POINTS = 40000;
  constexpr int16_t MAP_TAP_RADIUS = 10, MAP_FIT_W = 304, MAP_FIT_H = 176;
  void map_px17(double lon, double lat, int32_t* x, int32_t* y);  // pixel global no zoom 17 (floor)
  struct MapView { int32_t cx17 = 0, cy17 = 0; uint8_t z = MAP_ZMIN; };
  void map_origin(const MapView& v, int16_t w, int16_t h, int32_t* x0, int32_t* y0); // canto sup. esq. no zoom v.z
  struct TileBlit { int32_t tx, ty; int16_t sx, sy, dx, dy, w, h; };
  int map_blits(const MapView& v, int16_t w, int16_t h, TileBlit* out, int max); // linha a linha (ty, depois tx)
  void map_zoom(MapView& v, int delta);                       // limita a 12..17; o centro fica
  void map_pan(MapView& v, int16_t dx, int16_t dy);           // arrastar dx para a direita move o centro dx*2^(17-z) para a esquerda
  bool map_to_screen(const MapView& v, int32_t x17, int32_t y17, int16_t w, int16_t h, int16_t* sx, int16_t* sy);
  uint8_t map_fit(int32_t minx17, int32_t miny17, int32_t maxx17, int32_t maxy17, int16_t w, int16_t h); // maior z que cabe; nada cabe: 12
  int map_nearest(const int16_t* sx, const int16_t* sy, int n, int16_t tx, int16_t ty, int16_t radius);  // -1 se nenhum
  void map_tile_path(char* out, size_t n, uint8_t z, int32_t tx, int32_t ty);  // "/mapa/17/48549/74366.565"
  bool map_popup_wigle(const HistCols& c, const char* line, char* l1, char* l2, char* l3, size_t n); // SSID, "-55 dBm", MAC
  bool map_popup_geo(const char* line, char* l1, char* l2, size_t n);  // "14:32:07", "-23.56140 -46.65590"
  ```

- Produces, em `line_reader.h`: `template <typename F> struct LineReaderT`.
  - É o mesmo comportamento do `LineReader` atual do `main.cpp`: buffer de 512, corta as linhas longas e ignora `\r`.
  - Construtor `LineReaderT(F& f, uint32_t start = 0)`. Membro `uint32_t lineStart`: a posição no arquivo do 1º byte da última linha devolvida por `next`.
  - `F` precisa ter `int read(uint8_t*, size_t)`.

- [ ] **Step 1: Write the failing tests** em `test/test_native_map/test_main.cpp`. Valores calculados com o gerador do PC (`tools/mapa/tiles.py`).

```cpp
void test_px17_masp() { int32_t x, y; map_px17(-46.6559, -23.5614, &x, &y);
    TEST_ASSERT_EQUAL_INT32(12428570, x); TEST_ASSERT_EQUAL_INT32(19037944, y); }
void test_blits_masp_z17() {  // vista 320x240 no MASP, z17: 4 recortes
    MapView v{12428570, 19037944, 17}; TileBlit b[6];
    TEST_ASSERT_EQUAL(4, map_blits(v, 320, 240, b, 6));
    // b[0] = {48548, 74366, sx 122, sy 128, dx 0, dy 0, w 134, h 128}
    // b[1] = {48549, 74366, sx 0, sy 128, dx 134, dy 0, w 186, h 128}
    // b[2] = {48548, 74367, sx 122, sy 0, dx 0, dy 128, w 134, h 112}
}
void test_blits_z12_usa_shift() {   // mesmo centro no z12: origem = (388392-160, 594935-120); tx do 1o recorte = 388232/256 = 1516
void test_blits_canto_negativo() {  // vista com cx17 = 100, z17: origem negativa -> o recorte com tx negativo e devolvido
                                    // com tx = -1 (o main nao acha o arquivo e desenha preto); nada de divisao/shift errado
void test_zoom_limites() {          // z17 +1 -> 17; z12 -1 -> 12; z16 -1 -> 15; cx17/cy17 iguais
void test_pan_escala() {            // z17 pan(10, 0) -> cx17 - 10; z15 pan(10, -4) -> cx17 - 40, cy17 + 16
void test_to_screen_centro() {      // ponto = centro -> (160, 120), true; ponto 1000 px fora -> false
void test_fit_bairro() {            // caixa do bairro da Paulista em px17 (lon -46.672..-46.635, lat -23.578..-23.552) em 304x176 -> 13
void test_fit_ponto_unico() {       // min == max -> 17
void test_fit_sem_pontos() {        // caixa invertida (min > max, nenhum ponto) -> 12, sem travar
void test_fit_grande_sp() {         // caixa da Grande SP inteira -> 12
void test_nearest() {               // pontos (10,10) (100,100) (105,103); toque (103,101) r10 -> 2; toque (200,200) -> -1
void test_tile_path() {             // map_tile_path(.., 17, 48549, 74366) -> "/mapa/17/48549/74366.565"
void test_popup_wigle() {           // cabecalho "MAC,SSID,AuthMode,FirstSeen,Channel,RSSI,CurrentLatitude,CurrentLongitude,AltitudeMeters,AccuracyMeters,Type"
                                    // linha "3C:84:6A:9F:01:7E,LabAudit_5G,[WPA2],2026-12-01 10:00:00,6,-55,-23.5614,-46.6559,800,5,WIFI"
                                    // -> "LabAudit_5G", "-55 dBm", "3C:84:6A:9F:01:7E"
void test_popup_wigle_ssid_virgula() { // SSID "Cafe, Bar" sem aspas (ssidComma) -> l1 "Cafe, Bar", l2 "-71 dBm"
void test_popup_wigle_oculta() {    // SSID vazio -> "(oculta)"
void test_popup_geo() {             // "14:32:07,-23.561400,-46.655900,812.0,9,0.9" -> "14:32:07", "-23.56140 -46.65590"
void test_lineReader_offsets() {    // conteudo "ab\ncd\r\nefg" -> linhas "ab"@0, "cd"@3, "efg"@7
void test_lineReader_offsets_longo() { // 3 linhas de 600 bytes (passam do buffer de 512): lineStart 0, 601, 1202
void test_lineReader_start() {      // LineReaderT(f, 1000) depois de um seek: o lineStart da 1a linha e 1000
```

  Para `test_popup_wigle_ssid_virgula`, monte `HistCols` com `history_cols_from_header` e use uma linha em que o SSID ocupe 2 campos. A regra de `ssidComma` e `history_extra` já existe em `history_logic.h`; leia antes de escrever o teste.

- [ ] **Step 2: Run the tests to verify they fail**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native -f test_native_map`
  - Expected: erro de compilação com `map_logic.h: No such file or directory`.

- [ ] **Step 3: Implement `map_logic.h` and `line_reader.h`**
  - A projeção é a mesma de `tools/mapa/tiles.py`, em `double`, com `floor` no zoom 17.
  - No zoom z, a origem é `(cx17 >> (17 - z)) - w/2`. Use shift aritmético e trate a divisão por 256 com `floor`, para os negativos.
  - Os quadros de informação usam `csv_field`, `history_extra` e `history_col`.

- [ ] **Step 4: Run the tests to verify they pass**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native`
  - Expected: todos os testes nativos passam (os 125 antigos e os novos).

- [ ] **Step 5: Commit**

```bash
git add include/map_logic.h include/line_reader.h test/test_native_map
git commit -m "feat: logica do mapa (projecao, recortes, ajuste, toque) e leitor de linhas com posicao"
```

---

### Task 2: arraste no touch e MID segurado no joystick

**Files:**
- Modify: `include/touch_logic.h` (acrescentar no fim)
- Modify: `include/joystick_logic.h`
- Test: `test/test_native_touch/test_main.cpp` e `test/test_native_joystick/test_main.cpp` (acrescentar)

**Interfaces:**
- Produces, em `touch_logic.h`:

  ```cpp
  constexpr int16_t MAP_DRAG_PX = 6;
  struct DragState { bool down = false; bool dragging = false; uint16_t x0 = 0, y0 = 0, lx = 0, ly = 0; };
  enum class DragEv { None, Tap, Move };
  struct DragOut { DragEv ev = DragEv::None; int16_t dx = 0, dy = 0; uint16_t x = 0, y = 0; };
  DragOut drag_update(DragState& s, bool down, uint16_t x, uint16_t y);
  ```

  - O `Tap` sai **ao soltar**, com a posição do aperto, se o dedo nunca se afastou mais de 6 px.
  - O `Move` sai enquanto arrasta, com o deslocamento desde a última leitura. O 1º `Move` conta desde o aperto.

- Produces, em `joystick_logic.h`:
  - `JoyState` ganha `uint32_t stableSince = 0; bool holdDone = false;`, atualizados quando `stable` muda.
  - `constexpr uint32_t MAP_HOLD_MS = 600;`
  - `bool joy_hold(JoyState& s, uint8_t mask, uint32_t now, uint32_t ms)`: verdadeiro **uma vez** quando `stable == mask` está assim há `ms` ou mais.

- [ ] **Step 1: Write the failing tests**

```cpp
// test_native_touch
void test_drag_tap_parado() {            // aperta (50,50), solta -> Tap em (50,50); durante: None
void test_drag_tap_tremido() {           // aperta (50,50), (53,52), solta -> Tap em (50,50)
void test_drag_move() {                  // aperta (50,50), (60,50) -> Move dx 10 dy 0; (65,52) -> Move dx 5 dy 2; solta -> None
void test_drag_tap_depois_de_arraste() { // arraste completo e depois aperta (20,220) e solta -> Tap em (20,220), sem Move
// test_native_joystick
void test_hold_mid_uma_vez() {           // MID de 0 a 2000 ms: Select em 30; joy_hold(MID, 600) verdadeiro so uma vez, a partir de 630
void test_hold_soltar_antes() {          // MID de 0 a 400 e solta: joy_hold nunca verdadeiro
```

- [ ] **Step 2: Run the tests to verify they fail**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native -f test_native_touch -f test_native_joystick`
  - Expected: erro de compilação com `drag_update` / `joy_hold` não declarados.

- [ ] **Step 3: Implement** as funções acima.

- [ ] **Step 4: Run the tests to verify they pass**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native`
  - Expected: todos passam.

- [ ] **Step 5: Commit**

```bash
git add include/touch_logic.h include/joystick_logic.h test/test_native_touch test/test_native_joystick
git commit -m "feat: arraste no touch e MID segurado no joystick"
```

---

### Task 3: tela do mapa no Histórico (carregar e desenhar)

**Files:**
- Modify: `src/main.cpp`:
  - trocar o `struct LineReader` local por `using LineReader = LineReaderT<File>;`;
  - acrescentar a seção "Mapa";
  - `runHistoryApp` passa a chamar `runMapView` no lugar de `showHistoryDetail` quando há PSRAM.

**Interfaces:**
- Consumes: tudo da Task 1. O `menuFb`/`menuFbReady` já existem.
- Produces (no `main.cpp`, usados pela Task 4):

  ```cpp
  struct MapPoint { int32_t x17, y17; uint32_t off; int8_t rssi; uint8_t pad[3]; };  // 16 bytes
  MapPoint* mapPts; int mapN; bool mapPartial; MapView mapView; LogKind mapKind; HistCols mapCols;
  bool mapLoad(const HistEntry& e);   // false = erro ao abrir / sem memoria; "sair"/RST cancelam (histScanTick)
  void mapDrawFrame(const HistEntry& e, bool cursor, int popupIdx);  // compoe no menuFb e envia
  void runMapView(const HistEntry& e);  // carrega, ajusta, desenha e espera (a interacao entra na Task 4)
  ```

- **Decisões:**
  - **Alocação:** `mapPts = (MapPoint*)ps_malloc(MAP_MAX_POINTS * sizeof(MapPoint))` ao abrir (~640 KB) e `free` ao sair. Se a alocação falhar, usa o `showHistoryDetail` antigo.
  - **Carga:** uma passada com `LineReader`.
    - Por linha: `history_point`; para o WiGLE, `wigle_rssi`; guarda `map_px17` e `lineStart`.
    - Acumula a caixa em px17 e o resumo do detalhe atual: pontos e distância para trajeto; redes e "com posição" para WiGLE; início e fim.
    - Para em `MAP_MAX_POINTS` e marca `mapPartial`.
    - Chama `histScanTick` a cada 64 linhas.
  - **Ajuste:**
    - `mapView.z = map_fit(caixa, MAP_FIT_W, MAP_FIT_H)` e centro no meio da caixa.
    - Sem pontos: centro na Grande SP (lon -46,6333, lat -23,5505), z 12.
  - **Quadrados:**
    - Para cada `TileBlit`, abre `map_tile_path`. Para cada linha do recorte, faz `seek((sy+r)*512 + sx*2)` e lê `w*2` bytes num `uint8_t buf[640]` estático.
    - Copia para o buffer do sprite (`menuFb.getPointer()`), na posição `((dy+r)*320 + dx)*2`, com `memcpy`.
    - Constante `MAP_BYTES_SWAP = false`: se as cores saírem erradas no aparelho, troque para `true`, e a cópia inverte cada par de bytes.
    - Arquivo ausente: `fillRect` preto e a grade (`0x0200`, a cada 32 px) só nesse recorte.
  - **Camadas por cima**, nesta ordem:
    1. Trajeto: `drawLine` verde `0x07E0` entre pontos consecutivos visíveis, círculo ciano no início e vermelho no fim.
    2. Redes: quadrado 3x3 na cor de `rssi_color`.
    3. Mira: "+" amarelo de 7 px no centro, só quando `cursor`.
    4. Barra superior (0..13): fundo preto e `"MAPA // <nome sem pasta, 20 chars>  <n> PTS  Z<z>"`, mais `" PARCIAL"` quando for o caso. Badge do REC (`drawRecBadge`).
    5. Rodapé: o resumo em `y=204` à esquerda, e `"(c) OpenStreetMap"` à direita (`TR_DATUM`, x=316, y=206).
    6. Botões `+` (x=4), `-` (x=52) e `sair` (x=272), em y=218 (`drawButton`/`launcher_exit_draw` desenham no `tft`; aqui desenhe no sprite com as mesmas medidas).
    7. Quadro de informação quando `popupIdx >= 0`, explicado na Task 4.
  - **Ponto na tela:** `map_to_screen` com os x/y do zoom 17. Nada de cálculo de lat/lon no desenho.

- [ ] **Step 1: Refatore o `LineReader`** para o `line_reader.h`.
  - Run: `~/.platformio/penv/Scripts/pio.exe run -e esp32-s3-devkitc-1`
  - Expected: SUCCESS, com o Histórico e o RuView sem mudança de comportamento (a lógica é a mesma e está testada na Task 1).

- [ ] **Step 2: Implemente `mapLoad`, `mapDrawFrame` e `runMapView`.**
  - Nesta tarefa, `runMapView` só espera o "sair" ou o RST (`exit_hit` no toque ou `JoyEvent::Back`).
  - `runHistoryApp` chama `runMapView` no lugar de `showHistoryDetail`.
  - Depois de desenhar, `focusSet(MAP_BTN_TARGETS, 3, 2, true)` com `{+, -, sair}`.

- [ ] **Step 3: Build e medição**
  - Run: `~/.platformio/penv/Scripts/pio.exe run -e esp32-s3-devkitc-1`
  - Expected: SUCCESS. Anote a RAM e a flash. A RAM estática não deve subir mais que ~1 KB: os pontos ficam na PSRAM.

- [ ] **Step 4: Rode os testes nativos**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native`
  - Expected: todos passam.

- [ ] **Step 5: Commit**

```bash
git add src/main.cpp
git commit -m "feat: Historico abre o mapa com os pontos por cima (quadrados do SD)"
```

---

### Task 4: interação (arrastar, zoom, toque no ponto, joystick) e documentação

**Files:**
- Modify: `src/main.cpp` (`runMapView`)
- Modify: `CLAUDE.md`:
  - "Arquitetura": uma linha sobre o mapa;
  - "Medições": a nova medição;
  - "Pendências": itens do aparelho.

**Interfaces:**
- Consumes:
  - Task 2: `drag_update`, `DragOut`, `joy_hold`, `MAP_HOLD_MS`;
  - Task 3: `mapView`, `mapPts`, `mapDrawFrame`;
  - Task 1: `map_pan`, `map_zoom`, `map_nearest`, `map_popup_*`.

- **O laço do `runMapView`** (sem `idle()`), a cada ~10 ms:
  1. `gpsPoll()` e `geoRecTick()`.
  2. Lê o touch com `ft6336_sample`. Com `Error`, ignora a leitura.
  3. Passa a leitura para `drag_update` e trata o resultado:
     - **`Move`:** `map_pan`, fecha o quadro de informação e redesenha. Durante o arraste, redesenha no máximo a cada 80 ms e uma vez ao soltar.
     - **`Tap`:** testa nesta ordem:
       1. `exit_hit` → sair.
       2. Botão `+` ou `-` (`rect_hit` com `EXIT_HIT_PAD`) → `map_zoom(±1)` e redesenha.
       3. Senão, projeta os pontos visíveis em dois arrays `int16_t` estáticos de `MAP_MAX_POINTS`, que vão na PSRAM junto com os pontos (`ps_malloc`, ~160 KB), e chama `map_nearest(..., MAP_TAP_RADIUS)`.
       4. Achou → abre o quadro do ponto. Não achou → fecha o quadro.
  4. **Joystick** (`joyPoll` e `joy_hold`):
     - **Modo mapa:**
       - setas → `map_pan` de 80 px (horizontal) ou 60 px (vertical), no sentido de "olhar para lá" (direita = o mapa anda para a esquerda);
       - MID → `map_nearest` a partir do centro (160,120), com raio 20;
       - `joy_hold(JOY_MID, MAP_HOLD_MS)` → modo botões;
       - `Back` → sair.
     - **Modo botões:** os eventos vão para `joyHandle` (cursor, MID toca, RST toca no "sair"), e `joy_hold` volta ao modo mapa.
     - A mira só aparece no modo mapa depois do 1º uso do joystick (`joyUsed`).
- **Quadro de informação:**
  - `f.seek(mapPts[i].off)` e uma linha com `LineReader`.
  - Texto: `map_popup_wigle` (com `mapCols`) ou `map_popup_geo`.
  - Desenho: retângulo preto com borda ciano, 3 linhas de texto, posicionado ao lado do ponto e dentro da tela (as bordas empurram para dentro), mais um círculo ciano de 5 px no ponto.
  - O arquivo fica aberto enquanto a tela está aberta e fecha ao sair.
- **Ao sair:** `free` nos buffers, `mapPts = nullptr`, volta ao Histórico (`drawHistoryList` e `tapLatch = TapLatch()`).

- [ ] **Step 1: Implemente a interação** como descrito.
- [ ] **Step 2: Build e medição**
  - Run: `~/.platformio/penv/Scripts/pio.exe run -e esp32-s3-devkitc-1`
  - Expected: SUCCESS. Anote a RAM e a flash.
- [ ] **Step 3: Testes nativos**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native`
  - Expected: todos passam.
- [ ] **Step 4: Atualize o `CLAUDE.md`:**
  - **Arquitetura:** o mapa no Histórico (`map_logic.h`, quadrados em `/mapa`, pontos na PSRAM).
  - **Medições:** a medição nova.
  - **Pendências do aparelho:**
    - cores dos quadrados (`MAP_BYTES_SWAP`);
    - tempo de redesenho (meta: menos de 0,5 s);
    - arraste com o dedo;
    - toque num ponto;
    - joystick no mapa;
    - arquivo com mais de 40 mil pontos.
- [ ] **Step 5: Commit**

```bash
git add src/main.cpp CLAUDE.md
git commit -m "feat: mapa da analise com arraste, zoom, toque no ponto e joystick"
```
