# Joystick 5D no launcher — plano de implementação (fase 1)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** navegar em todas as telas do launcher com o joystick 5D, sem tirar o touch.

**Architecture:**

- **Toque virtual.** O joystick não ganha caminho próprio em cada tela. Cada tela publica uma lista de **alvos de foco**, que são os retângulos que ela já aceita por toque. O joystick move o foco entre esses alvos. O MID põe no `tapLatch` um "toque" no centro do alvo focado, e os handlers de toque existentes fazem o resto.
- **Lógica pura.** O debounce, a repetição e a escolha do próximo alvo ficam em `include/joystick_logic.h`, testados no PC. O `main.cpp` só lê os pinos e desenha o cursor.

**Tech Stack:** Arduino-ESP32 (core 4.0.0, `espressif32@9.0.0`), TFT_eSPI, Unity (`pio test -e native`).

**Spec:** `docs/superpowers/specs/2026-12-04-launcher-opcao-b-design.md`, seções 5, 6 e 7 (linha do launcher) e fase 1 da seção 11.

## Global Constraints

- **Pinos**, ativos em nível baixo, com `INPUT_PULLUP`; o COM do módulo vai ao GND:
  - UP = GPIO 40, DWN = 41, LFT = 42, RHT = 47, MID = 48.
  - SET fica sem ligação. O RST continua no GPIO 4 e não passa por este código.
- **Debounce:** 30 ms.
- **Repetição:** só em cima e baixo. Primeira repetição em 400 ms, depois a cada 120 ms.
- **Duas direções ao mesmo tempo:** nenhum evento.
- O touch continua funcionando igual. O cursor só aparece depois do 1º uso do joystick.
- O MID equivale a tocar no item focado. O LFT equivale a "voltar" (ver a decisão do Task 3).
- **Sistema leve** (`CLAUDE.md`):
  - nada de alocação dinâmica no laço;
  - registrar a RAM e a flash do build no `CLAUDE.md`.
- **Commits** só com o ok da usuária (`CLAUDE.md`). Os passos "Commit" abaixo valem quando ela autorizar.

## Review Focus

1. **Chave com repique** (bounce de alguns ms ao apertar) deve gerar um único evento. Teste: `test_bounce_single_event` (Task 1).
2. **Segurar o MID não pode repetir a seleção:** abriria o firmware ou o modal várias vezes. Teste: `test_mid_no_repeat` (Task 1).
3. **Lista do histórico que encolhe:** depois de trocar de página ou ter menos de 8 linhas, o índice do foco não pode passar do número de alvos. Teste: `test_move_clamps_stale_index` (Task 2).
4. **Primeiro uso do joystick:** com o foco ainda inexistente, o primeiro aperto só mostra o cursor e não seleciona nada. Teste: `test_move_from_no_focus` (Task 2). No Task 3, o MID com o foco em -1 não injeta toque.
5. **LFT sem alvo à esquerda numa tela sem "voltar"** (o menu) não faz nada. Teste: `test_left_without_target_keeps_index` (Task 2).

---

### Task 1: Debounce e eventos do joystick

**Files:**
- Create: `include/joystick_logic.h`
- Test: `test/test_native_joystick/test_main.cpp`

**Interfaces:**
- Produces:
  - `constexpr uint8_t JOY_UP = 1, JOY_DOWN = 2, JOY_LEFT = 4, JOY_RIGHT = 8, JOY_MID = 16;`
  - `enum class JoyEvent : uint8_t { None, Up, Down, Left, Right, Select };`
  - `struct JoyState { ... };` (o construtor padrão representa "nada apertado")
  - `JoyEvent joy_update(JoyState& s, uint8_t pressedMask, uint32_t nowMs);`
  - `constexpr uint32_t JOY_DEBOUNCE_MS = 30, JOY_REPEAT_FIRST_MS = 400, JOY_REPEAT_MS = 120;`

**Regra:**

- A máscara só vira o estado estável quando fica igual por `JOY_DEBOUNCE_MS`.
- Quando o estado estável muda para **um único bit**, sai o evento desse bit.
- Com o UP ou o DOWN estável, repete em `evento + 400` e depois a cada `120`.
- Máscara com mais de um bit: nenhum evento. Soltar: nenhum evento.

- [ ] **Step 1: Escrever os testes**

```cpp
#include <unity.h>
#include "joystick_logic.h"
void setUp() {}
void tearDown() {}

void test_press_after_debounce() {
    JoyState s;
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_UP, 0));
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_UP, 29));
    TEST_ASSERT_EQUAL(JoyEvent::Up, joy_update(s, JOY_UP, 30));
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_UP, 40));
}
void test_bounce_single_event() {
    JoyState s;
    joy_update(s, JOY_MID, 0);
    joy_update(s, 0, 10);
    joy_update(s, JOY_MID, 15);
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_MID, 40));
    TEST_ASSERT_EQUAL(JoyEvent::Select, joy_update(s, JOY_MID, 45));
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_MID, 60));
}
void test_release_no_event() {
    JoyState s;
    joy_update(s, JOY_RIGHT, 0);
    joy_update(s, JOY_RIGHT, 30);
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, 0, 100));
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, 0, 130));
}
void test_repeat_up_down() {
    JoyState s;
    joy_update(s, JOY_DOWN, 0);
    TEST_ASSERT_EQUAL(JoyEvent::Down, joy_update(s, JOY_DOWN, 30));
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_DOWN, 429));
    TEST_ASSERT_EQUAL(JoyEvent::Down, joy_update(s, JOY_DOWN, 430));
    TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_DOWN, 549));
    TEST_ASSERT_EQUAL(JoyEvent::Down, joy_update(s, JOY_DOWN, 550));
}
void test_mid_no_repeat() {
    JoyState s;
    int n = 0;
    for (uint32_t t = 0; t <= 2000; t += 10)
        if (joy_update(s, JOY_MID, t) == JoyEvent::Select) n++;
    TEST_ASSERT_EQUAL(1, n);
}
void test_left_right_no_repeat() {
    JoyState s;
    int n = 0;
    for (uint32_t t = 0; t <= 2000; t += 10)
        if (joy_update(s, JOY_LEFT, t) != JoyEvent::None) n++;
    TEST_ASSERT_EQUAL(1, n);
}
void test_two_directions_none() {
    JoyState s;
    for (uint32_t t = 0; t <= 1000; t += 10)
        TEST_ASSERT_EQUAL(JoyEvent::None, joy_update(s, JOY_UP | JOY_LEFT, t));
}
// + main() com RUN_TEST de cada um (padrao de test/test_native_exit)
```

- [ ] **Step 2: Rodar e ver falhar.**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native -f test_native_joystick`
  - Expected: erro de compilação, porque `joystick_logic.h` ainda não existe.
- [ ] **Step 3: Implementar `joy_update`** em `include/joystick_logic.h`.
  - Sem Arduino; só `<stdint.h>`.
  - O `JoyState` guarda a máscara bruta, desde quando ela está igual, a máscara estável e o próximo instante de repetição.
- [ ] **Step 4: Rodar.**
  - Run: o mesmo comando do Step 2.
  - Expected: `7 Tests 0 Failures`.
- [ ] **Step 5: Commit**
  - `git add include/joystick_logic.h test/test_native_joystick`
  - `git commit -m "feat: logica pura do joystick 5D (debounce e repeticao)"`

---

### Task 2: Escolha do próximo alvo (foco)

**Files:**
- Modify: `include/joystick_logic.h`
- Test: `test/test_native_joystick/test_main.cpp`

**Interfaces:**
- Consumes: `JoyEvent` (Task 1).
- Produces:
  - `struct FocusRect { int16_t x, y, w, h; };`
  - `int focus_move(const FocusRect* t, int n, int cur, JoyEvent dir);`
  - `void focus_center(const FocusRect& r, uint16_t* x, uint16_t* y);`, que dá `x + w/2` e `y + h/2`.

**Regra do `focus_move`:**

- Casos de borda:
  - `n <= 0` → `-1`.
  - `cur < 0` ou `cur >= n` → `0`.
  - `Select` ou `None` → `cur`.
- Candidatos: só os alvos cujo centro está **estritamente** na direção pedida, no eixo principal, em relação ao centro do atual.
  - O escore é `|delta no eixo principal| + 2 * |delta no outro eixo|`. Vence o menor escore; no empate, o menor índice.
  - Sem candidato: devolve `cur`.

Layout do menu usado nos testes. É a mesma tabela `MENU_TARGETS` do Task 3; os centros caem nas zonas de `handleLauncherTouch`:

```cpp
static const FocusRect MENU[] = {
    {20, 50, 120, 30},  {180, 50, 120, 30},   // 0 BRUCE, 1 GHOST
    {20, 160, 120, 30}, {180, 160, 120, 30},  // 2 MARAUDER, 3 MAPA
    {60, 100, 40, 14},  {220, 100, 40, 14},   // 4 (i) Bruce, 5 (i) Ghost
    {60, 211, 40, 14},  {220, 211, 40, 14},   // 6 (i) Marauder, 7 (i) Mapa
    {20, 2, 120, 14},                         // 8 titulo (POST); centro x=80 alinhado com BRUCE
};
const int MENU_N = 9;
```

- [ ] **Step 1: Escrever os testes**

```cpp
void test_move_right_and_down() {
    TEST_ASSERT_EQUAL(1, focus_move(MENU, MENU_N, 0, JoyEvent::Right));
    TEST_ASSERT_EQUAL(4, focus_move(MENU, MENU_N, 0, JoyEvent::Down));
    TEST_ASSERT_EQUAL(2, focus_move(MENU, MENU_N, 4, JoyEvent::Down));
    TEST_ASSERT_EQUAL(8, focus_move(MENU, MENU_N, 0, JoyEvent::Up));
}
void test_left_without_target_keeps_index() {
    TEST_ASSERT_EQUAL(0, focus_move(MENU, MENU_N, 0, JoyEvent::Left));
    TEST_ASSERT_EQUAL(6, focus_move(MENU, MENU_N, 6, JoyEvent::Down));
}
void test_move_from_no_focus() {
    TEST_ASSERT_EQUAL(0, focus_move(MENU, MENU_N, -1, JoyEvent::Down));
}
void test_move_clamps_stale_index() {
    TEST_ASSERT_EQUAL(0, focus_move(MENU, 3, 7, JoyEvent::Up));
    TEST_ASSERT_EQUAL(-1, focus_move(MENU, 0, 2, JoyEvent::Up));
}
void test_select_keeps_index() {
    TEST_ASSERT_EQUAL(5, focus_move(MENU, MENU_N, 5, JoyEvent::Select));
}
void test_center() {
    uint16_t x, y;
    focus_center(MENU[4], &x, &y);
    TEST_ASSERT_EQUAL(80, x);
    TEST_ASSERT_EQUAL(107, y);
}
```

- [ ] **Step 2: Rodar e ver falhar.**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native -f test_native_joystick`
  - Expected: erro de compilação, porque `FocusRect` e `focus_move` não existem.
- [ ] **Step 3: Implementar `focus_move` e `focus_center`** em `include/joystick_logic.h`.
- [ ] **Step 4: Rodar a suíte nativa inteira.**
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native`
  - Expected: todos passam; os 102 de antes mais os 13 novos.
- [ ] **Step 5: Commit**
  - `git commit -m "feat: navegacao de foco por direcao para o joystick"`

---

### Task 3: Joystick nas telas do launcher

**Files:**
- Modify: `include/pinout_config.h`, para os pinos `PIN_JOY_UP 40`, `PIN_JOY_DOWN 41`, `PIN_JOY_LEFT 42`, `PIN_JOY_RIGHT 47` e `PIN_JOY_MID 48`.
- Modify: `src/main.cpp`.
- Modify: `CLAUDE.md`.

**Interfaces:**
- Consumes: `joy_update`, `focus_move`, `focus_center` e `FocusRect` (Tasks 1 e 2); `latch_put` e `TapLatch` (`touch_logic.h`).
- Produces, em `main.cpp`:
  - `void focusSet(const FocusRect* t, int n, int backIdx, bool inFrame);`
  - `JoyEvent joyPoll();`
  - `void joyHandle(JoyEvent e, bool keepTaps);`

**Comportamento:**

- **Estado global:** `focusT`, `focusN`, `focusIdx` (começa em `-1`), `focusBack` e `joyUsed` (começa em `false`).
  - O `focusSet` troca a tela.
  - Se o ponteiro `t` mudou, `focusIdx = joyUsed ? 0 : -1`.
  - Se o ponteiro é o mesmo, só faz clamp: `focusIdx >= n` → `0`.
  - Com `inFrame == false` e o cursor visível, desenha o cursor.
- **`joyPoll()`:** lê os 5 pinos e monta a máscara (`digitalRead == LOW`). Chama `joy_update` com `millis()`.
- **`joyHandle(e, keepTaps)`:**
  - Na 1ª vez, ou com `focusIdx < 0`: `joyUsed = true`, `focusIdx = 0`, desenha o cursor e mais nada. Nem o MID age.
  - **Direção:** `focus_move`. Se mudou, apaga o cursor antigo e desenha o novo.
  - **"Voltar":** se a direção era `Left`, o índice não mudou e `focusBack >= 0`, injeta um toque no centro de `focusT[focusBack]`.
  - **`Select`:** injeta um toque no centro do alvo focado.
  - Injetar o toque é `latch_put(tapLatch, cx, cy)`, e só acontece com `keepTaps == true`.
- **`idle()`:** a cada volta, `JoyEvent e = joyPoll(); if (e != JoyEvent::None) joyHandle(e, keepTaps);`.
- **`histScanTick()`:** também cancela quando `joyPoll() == JoyEvent::Left`.
- **Cursor:**
  - Fora do menu: `tft.drawRect(x-3, y-3, w+6, h+6, TFT_YELLOW)`. Para apagar, a mesma chamada em `TFT_BLACK`.
  - No menu (`inFrame == true`): o `renderMenuChrome(g)` desenha o retângulo amarelo no próprio quadro, sem desenhar direto na tela, para não piscar.
- **`setup()`:** `pinMode(PIN_JOY_*, INPUT_PULLUP)` nos 5 pinos.
- **Aviso sem touch** em `renderMenuChrome`: passa a dizer `"TOUCH NAO RESPONDE - USE O JOYSTICK"`, porque agora dá para escolher sem touch.

**Alvos por tela** (`backIdx` entre parênteses):

| Tela | Onde chamar `focusSet` | Alvos |
|---|---|---|
| Menu | no `loop()`, com o estado `STATE_LAUNCHER_MENU` | `MENU_TARGETS` do Task 2 (`-1`, `inFrame = true`) |
| Geo | depois de `drawGeoScreen()` e de `drawGeoButtons()` | REC, HIST e RADAR (`{X, EXIT_BTN_Y, EXIT_BTN_W, EXIT_BTN_H}`) e sair (`{EXIT_BTN_X, EXIT_BTN_Y, ...}`) (`3`) |
| Histórico | no fim de `drawHistoryList()` | `histTargets[HIST_ROWS + 3]`, estático: as linhas visíveis `{8, HIST_LIST_Y + i*HIST_ROW_H, 304, HIST_ROW_H - 2}`, depois ACIMA, ABAIXO e sair (back = índice do sair) |
| Detalhe e `waitExitTap` | dentro de `waitExitTap()` | só o sair (`0`) |
| RuView | no fim de `rvDraw()` | TROCA, se `rvWigleCount() > 1`, e sair (back = sair) |
| Modal `(i)` | antes do laço de espera | `{100, 178, 120, 14}`, a faixa "[ TOQUE PARA FECHAR ]" (`0`) |

**Decisão (registrar no ledger):**

- O spec diz "LFT = voltar", mas no menu 2x2 o LFT também precisa mover entre as colunas.
- Regra adotada: o LFT move quando há alvo à esquerda e vira "voltar" quando não há.
- Custo se estiver errada: na Geo, apertar LFT com o foco no REC sai da tela (o REC para). É o mesmo que tocar em "sair".

**Passos:**

- [ ] **Step 1:** pinos no `pinout_config.h` e `INPUT_PULLUP` no `setup()`.
- [ ] **Step 2:** estado do foco, `focusSet`, `joyPoll`, `joyHandle` e o cursor no `main.cpp`. Ligar o `joyHandle` no `idle()` e no `histScanTick()`.
- [ ] **Step 3:** chamar `focusSet` em cada tela da tabela, e desenhar o cursor dentro do `renderMenuChrome`.
- [ ] **Step 4:** compilar o launcher.
  - Run: `~/.platformio/penv/Scripts/pio.exe run -e esp32-s3-devkitc-1`
  - Expected: `SUCCESS`. Anotar a RAM e a flash; a referência atual é 31.808 B e 453.285 B.
- [ ] **Step 5:** rodar a suíte nativa.
  - Run: `~/.platformio/penv/Scripts/pio.exe test -e native`
  - Expected: tudo passa.
- [ ] **Step 6:** atualizar o `CLAUDE.md`.
  - **Arquitetura:** uma linha. O joystick 5D fica nos GPIO 40/41/42/47/48 (`joystick_logic.h`). As telas publicam alvos com `focusSet`, e o MID vira toque no alvo.
  - **Armadilhas:** uma linha. Tela nova precisa chamar `focusSet` depois de desenhar, senão o joystick continua nos alvos da tela anterior.
  - **Medições:** a RAM e a flash do Step 4, com a data.
  - **Pendências:** uma linha. Testar o joystick em cada tela no aparelho e conferir se o LED RGB da DevKit no GPIO 48 interfere.
- [ ] **Step 7: Commit**
  - `git add include/pinout_config.h src/main.cpp CLAUDE.md`
  - `git commit -m "feat: joystick 5D navega no launcher (toque virtual por alvos de foco)"`

**Verificação no aparelho:** depende do hardware e fica para a usuária. São os itens novos do `docs/checklist-primeira-ligacao.md`, que está na branch `revisao/docs-estado-real`:

- o joystick move o cursor em cada tela;
- o MID abre o item focado;
- o LFT sai da Geo, do Histórico e do RuView;
- segurar baixo rola a lista do histórico, com repetição.
