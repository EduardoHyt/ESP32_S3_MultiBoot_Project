#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <SD.h>
#include <TFT_eSPI.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include "pinout_config.h"
#include "icons_placeholder.h"
#include "xpt2046.h"
#include "launcher_exit.h"
#include <TinyGPSPlus.h>
#include "gps_logic.h"
#include "rf_check.h"
#include "geo_log.h"
#include "history_logic.h"
#include "rssi_logic.h"
#include "ruview_logic.h"
#include "joystick_logic.h"
#include "sd_info.h"
#include "line_reader.h"
#include "map_logic.h"
#include "live_load.h"
#include "wigle_writer.h"
#include <WiFi.h>

TFT_eSPI tft = TFT_eSPI();
// SPI unico do aparelho: o da TFT_eSPI (USE_FSPI_PORT). SD e radios usam este, nunca o SPI global.
static SPIClass& spiBus() { return TFT_eSPI::getSPIinstance(); }

// Framebuffer do menu na PSRAM (double-buffer): compoe o quadro fora da tela e o envia
// de uma vez, eliminando o flicker do launcher. Se a alocacao falhar (sem PSRAM),
// menuFbReady fica false e o menu desenha direto na tela, como antes.
TFT_eSprite menuFb = TFT_eSprite(&tft);
bool menuFbReady = false;

// Estados da Interface
enum UIState {
    STATE_LAUNCHER_MENU,
    STATE_GEO_RUVIEW,
    STATE_HISTORY,
    STATE_RUVIEW
};

UIState currentState = STATE_LAUNCHER_MENU;  // sem senha: liga direto no launcher

// Chuva Matrix
#define COLS (SCREEN_W / 8)  // uma coluna de chuva a cada 8 px
int dropY[COLS];
int dropSpeed[COLS];

// Status dos Módulos de Hardware
struct HardwareStatus {
    bool sdCard;
    bool cc1101;
    bool nrf24;
    bool pn532;
    bool gps;
    bool touch;
};
HardwareStatus hwStatus;

// GPS NEO-M8L (UART1)
TinyGPSPlus gps;
uint32_t gpsLastSentenceMs = 0;
void gpsPoll();

// Toque guardado durante esperas (para nao perder toques rapidos).
TapLatch tapLatch;
void idle(uint32_t ms, bool keepTaps = true);
bool geoRecTick();
bool takeTap(uint16_t* x, uint16_t* y);

// Joystick 5D: cada tela publica os alvos que ja aceita por toque (focusSet); o joystick
// move o cursor entre eles e o MID vira um toque no centro do alvo (via tapLatch).
JoyState joyState;
const FocusRect* focusT = nullptr;
int focusN = 0;
int focusIdx = -1;        // -1: sem cursor (o joystick ainda nao foi usado)
int focusBack = -1;       // alvo que o LFT aciona quando nao ha nada a esquerda
bool focusInFrame = false; // menu: o cursor vai no framebuffer, nao direto na tela
bool joyUsed = false;
uint32_t lastInputMs = 0;  // ultimo toque ou joystick (a tela do menu apaga sem uso)
constexpr uint32_t MENU_OFF_MS = 120000;
void focusSet(const FocusRect* t, int n, int backIdx, bool inFrame);
JoyEvent joyPoll();
void joyHandle(JoyEvent e, bool keepTaps);

// Alvos do menu (joystick e touch). O touch aceita o alvo + MENU_TOUCH_PAD de margem.
// A ordem importa no handleLauncherTouch: 0..3 firmwares/mapa, 4 titulo.
constexpr int16_t MENU_TOUCH_PAD = 10;
// Tela em pe: os 4 itens numa coluna (o joystick fica embaixo da tela: cima/baixo navegam).
constexpr int16_t MENU_ITEM_X = 30, MENU_ITEM_W = SCREEN_W - 60, MENU_ITEM_H = 40;
const FocusRect MENU_TARGETS[] = {
    {MENU_ITEM_X, 48, MENU_ITEM_W, MENU_ITEM_H},   // BRUCE
    {MENU_ITEM_X, 112, MENU_ITEM_W, MENU_ITEM_H},  // GHOST
    {MENU_ITEM_X, 176, MENU_ITEM_W, MENU_ITEM_H},  // MARAUDER
    {MENU_ITEM_X, 240, MENU_ITEM_W, MENU_ITEM_H},  // MAPA
    {8, 2, 130, 14},                               // titulo (POST)
};
const int MENU_TARGETS_N = sizeof(MENU_TARGETS) / sizeof(MENU_TARGETS[0]);
// Geo, Historico, mapas e RuView ficam deitados (rotacao 1, 320x240); so o menu e em pe.
// O "sair" dessas telas fica no canto inferior direito da tela deitada, a mesma distancia
// das bordas que na tela em pe (exit_logic.h).
constexpr int16_t LAND_W = 320, LAND_H = 240;
constexpr int16_t GEO_EXIT_X = LAND_W - (EXIT_SCREEN_W - EXIT_BTN_X);  // 272
constexpr int16_t GEO_BTN_Y = LAND_H - (EXIT_SCREEN_H - EXIT_BTN_Y);   // 218
inline bool geoExitHit(uint16_t x, uint16_t y) { return exit_hit_wh(x, y, LAND_W, LAND_H); }
inline bool geoRectHit(uint16_t x, uint16_t y, int16_t rx, int16_t ry, int16_t rw, int16_t rh, int16_t pad) {
    return rect_hit_wh(x, y, rx, ry, rw, rh, pad, LAND_W, LAND_H);
}
const FocusRect EXIT_TARGET[] = {{GEO_EXIT_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H}};

// Protótipos
void initMatrix();
void runHardwareDiagnostics();
bool ensureSd();
void renderMenuFrame();  // um quadro do menu (Matrix + rotulos) com double-buffer
void handleLauncherTouch(uint16_t x, uint16_t y);
void launchPartition(const char* label);
void runGeoRuViewApp();
void runHistoryApp();
void runRuViewApp();
void runLiveMap();
void drawExitButton(int16_t x, int16_t y, int16_t w, int16_t h, const char* label);
void drawGpsInfo();
GpsState gpsCurrentState();

#ifdef TOUCH_DEBUG
// Tela de calibracao (so com -DTOUCH_DEBUG): pede um toque em cada cruz, calcula a
// calibracao (xpt_cal_from_corners) e mostra os XPT_CAL_* para o platformio.ini. Depois fica
// num modo de teste: um ponto verde onde o toque cai com a calibracao nova.
static void calCross(int16_t x, int16_t y, uint16_t color) {
    tft.drawFastHLine(x - 10, y, 21, color);
    tft.drawFastVLine(x, y - 10, 21, color);
}

// Espera um toque firme, devolve a media do cru enquanto apoiado e espera soltar.
static void calCapture(uint16_t* rx, uint16_t* ry) {
    for (;;) {
        uint32_t sx = 0, sy = 0, n = 0;
        uint16_t x, y;
        while (true) {
            uint16_t z = xpt2046_raw(&x, &y);
            if (xpt_classify(z, x, y) == TouchSample::Down) break;
            delay(10);
        }
        delay(60);  // deixa a caneta assentar
        while (n < 16) {
            uint16_t z = xpt2046_raw(&x, &y);
            if (xpt_classify(z, x, y) != TouchSample::Down) break;
            sx += x; sy += y; n++;
            delay(10);
        }
        while (true) {  // espera soltar
            uint16_t z = xpt2046_raw(&x, &y);
            if (xpt_classify(z, x, y) != TouchSample::Down) break;
            delay(10);
        }
        delay(150);
        if (n >= 8) { *rx = sx / n; *ry = sy / n; return; }
    }
}

void touchCalibrationScreen() {
    // A calibracao (XPT_CAL_*) e medida deitada (rotacao 1); o launcher gira para a tela em pe.
    tft.setRotation(1);
    xpt2046_set_portrait(false);
    const int16_t m = XPT_CAL_MARGIN;
    const int16_t cx[4] = {m, (int16_t)(319 - m), m, (int16_t)(319 - m)};
    const int16_t cy[4] = {m, m, (int16_t)(239 - m), (int16_t)(239 - m)};
    uint16_t rx[4], ry[4];
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextDatum(MC_DATUM);
    tft.drawString("CALIBRACAO DO TOUCH", 160, 90, 2);
    if (!hwStatus.touch) {
        tft.setTextColor(TFT_RED, TFT_BLACK);
        tft.drawString("TOUCH NAO RESPONDE: CONFIRA T_DO/T_CS", 160, 120, 2);
    }
    for (uint8_t i = 0; i < 4; i++) {
        tft.drawString("Toque e segure na cruz amarela", 160, 120, 2);
        calCross(cx[i], cy[i], TFT_YELLOW);
        calCapture(&rx[i], &ry[i]);
        calCross(cx[i], cy[i], TFT_DARKGREY);
    }
    XptCal c = xpt_cal_from_corners(rx, ry);
    xpt2046_set_cal(c);
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_GREEN, TFT_BLACK);
    tft.drawString("FOTOGRAFE ESTA TELA", 160, 40, 2);
    char b[64];
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    snprintf(b, sizeof b, "X %u-%u  Y %u-%u", c.xMin, c.xMax, c.yMin, c.yMax);
    tft.drawString(b, 160, 70, 2);
    snprintf(b, sizeof b, "SWAP %d  INV_X %d  INV_Y %d", c.swapXY, c.invertX, c.invertY);
    tft.drawString(b, 160, 90, 2);
    for (uint8_t i = 0; i < 4; i++) {
        snprintf(b, sizeof b, "%u: %u,%u", i + 1, rx[i], ry[i]);
        tft.drawString(b, 160, 115 + i * 16, 1);
    }
    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    tft.drawString("Agora desenhe: o ponto segue a caneta?", 160, 190, 2);
    tft.setTextDatum(TL_DATUM);
    for (;;) {
        uint16_t x = 0, y = 0;
        if (xpt2046_sample(&x, &y) == TouchSample::Down) tft.fillCircle(x, y, 2, TFT_GREEN);
        delay(15);
    }
}
#endif

// Framebuffer na medida da tela (em pe ou deitada). Apaga antes: createSprite num sprite ja
// criado devolve o antigo, com a medida antiga.
void menuFbResize(int16_t w, int16_t h) {
    menuFb.deleteSprite();
    menuFb.setColorDepth(16);
    menuFbReady = (menuFb.createSprite(w, h) != nullptr);
}

void setup() {
    Serial.begin(115200);

    // Garantir que todos os dispositivos SPI iniciem desabilitados (HIGH)
    pinMode(PIN_TFT_CS, OUTPUT);   digitalWrite(PIN_TFT_CS, HIGH);
    pinMode(PIN_SD_CS, OUTPUT);    digitalWrite(PIN_SD_CS, HIGH);
    pinMode(PIN_CC1101_CS, OUTPUT);digitalWrite(PIN_CC1101_CS, HIGH);
    pinMode(PIN_NRF24_CS, OUTPUT); digitalWrite(PIN_NRF24_CS, HIGH);
    pinMode(PIN_TOUCH_CS, OUTPUT); digitalWrite(PIN_TOUCH_CS, HIGH);

    pinMode(PIN_TFT_BL, OUTPUT);
    digitalWrite(PIN_TFT_BL, HIGH);

    const uint8_t joyPins[] = {PIN_JOY_UP, PIN_JOY_DOWN, PIN_JOY_LEFT, PIN_JOY_RIGHT, PIN_JOY_MID};
    for (uint8_t p : joyPins) pinMode(p, INPUT_PULLUP);
    pinMode(PIN_EXIT_BTN, INPUT_PULLUP);  // RST do joystick: no launcher = voltar

    // O barramento SPI e aberto pelo tft.init() (pinos 11/12/13). Tela, SD e radios usam
    // o mesmo objeto (spiBus()): com dois objetos no mesmo SPI2 o core 3.x zera o barramento.
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);  // PN532

    // GPS sempre ativo, inclusive quando o boot pula o diagnostico
    Serial1.setRxBufferSize(1024);
    Serial1.begin(9600, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);

    tft.init();
    tft.setRotation(0); // em pe, 240x320 (joystick embaixo da tela)
    tft.fillScreen(TFT_BLACK);
    hwStatus.touch = xpt2046_begin(tft);  // touch no mesmo SPI: depois do tft.init()
#ifdef TOUCH_DEBUG
    touchCalibrationScreen();  // nao volta: so para calibrar
#endif

    initMatrix();
    // Framebuffer do menu (240x320x16bpp = 150KB) na PSRAM para o double-buffer.
    menuFbResize(SCREEN_W, SCREEN_H);
    // Liga (ou volta de um firmware pelo "sair") direto no menu, sem senha nem diagnostico.
    // O diagnostico (POST) roda ao tocar no titulo do menu.
    renderMenuFrame();
}

// Menu em pe (rotacao 0); Geo, Historico, mapas e RuView deitados (rotacao 1). Gira a tela
// o toque e o framebuffer (que os mapas tambem usam) juntos; so redesenha quem chama.
void screenPortrait(bool portrait) {
    uint8_t rot = portrait ? 0 : 1;
    if (tft.getRotation() == rot) return;
    tft.setRotation(rot);
    xpt2046_set_portrait(portrait);
    if (portrait) menuFbResize(SCREEN_W, SCREEN_H);
    else menuFbResize(LAND_W, LAND_H);
    tft.fillScreen(TFT_BLACK);
}

// Desenho do botao "sair" com TFT_eSPI (os firmwares usam o proprio callback).
void drawExitButton(int16_t x, int16_t y, int16_t w, int16_t h, const char* label) {
    tft.fillRect(x, y, w, h, TFT_BLACK);
    tft.drawRect(x, y, w, h, 0x07E0);
    tft.setTextDatum(MC_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(0x07E0);
    tft.drawString(label, x + w / 2, y + h / 2);
}

// Consome tudo que chegou do GPS sem bloquear.
void gpsPoll() {
    static uint32_t lastChecksumOk = 0;
    while (Serial1.available() > 0) gps.encode(Serial1.read());
    if (gps.passedChecksum() != lastChecksumOk) {
        lastChecksumOk = gps.passedChecksum();
        gpsLastSentenceMs = millis();
    }
}

// Espera lendo GPS e touch. keepTaps=false: le o touch (mantem o detector em dia)
// mas descarta o toque, para usar em transicoes de tela.
void idle(uint32_t ms, bool keepTaps) {
    uint32_t start = millis();
    do {
        gpsPoll();
        geoRecTick();  // REC continua gravando no HIST e no RADAR (so faz algo com o REC ligado)
        uint16_t tx, ty;
        if (xpt2046_tap(&tx, &ty)) {
            lastInputMs = millis();
            if (keepTaps) latch_put(tapLatch, tx, ty);
        }
        JoyEvent e = joyPoll();
        if (e != JoyEvent::None) joyHandle(e, keepTaps);
        delay(5);
    } while (millis() - start < ms);
}

// Cursor do joystick fora do menu: contorno 3 px em volta do alvo (apaga com TFT_BLACK).
bool focusGridBg = false;  // tela com a grade da Geo por baixo (o apagar redesenha a grade)

void focusDrawCursor(uint16_t color) {
    if (focusInFrame || focusIdx < 0 || focusIdx >= focusN) return;
    const FocusRect& r = focusT[focusIdx];
    tft.drawRect(r.x - 3, r.y - 3, r.w + 6, r.h + 6, color);
    if (color == TFT_BLACK && focusGridBg) {  // sem pontinhos pretos na grade
        GridSeg g[24];
        int n = focus_grid_repair(r.x - 3, r.y - 3, r.w + 6, r.h + 6, 32, g, 24);
        for (int i = 0; i < n; i++) {
            if (g[i].horiz) tft.drawFastHLine(g[i].x, g[i].y, g[i].len, 0x0200);
            else tft.drawFastVLine(g[i].x, g[i].y, g[i].len, 0x0200);
        }
    }
}

// Chame depois de desenhar a tela. Outra lista: cursor no 1o alvo (se o joystick ja
// foi usado); o menu volta ao item de onde saiu (um MID sem querer nao abre o Bruce).
// Mesma lista redesenhada (ex.: pagina do historico): mantem o indice.
void focusSet(const FocusRect* t, int n, int backIdx, bool inFrame) {
    static int menuSavedIdx = -1;
    if (t != focusT) {
        if (focusT == MENU_TARGETS) menuSavedIdx = focusIdx;
        focusIdx = focus_enter(t == MENU_TARGETS ? menuSavedIdx : -1, n, joyUsed);
    }
    if (focusIdx >= n) focusIdx = n > 0 ? 0 : -1;
    focusT = t;
    focusN = n;
    focusBack = backIdx;
    focusInFrame = inFrame;
    focusGridBg = false;  // so a Geo liga (depois do focusSet)
    focusDrawCursor(TFT_YELLOW);
}

JoyEvent joyPoll() {
    uint8_t m = 0;
    if (digitalRead(PIN_JOY_UP) == LOW) m |= JOY_UP;
    if (digitalRead(PIN_JOY_DOWN) == LOW) m |= JOY_DOWN;
    if (digitalRead(PIN_JOY_LEFT) == LOW) m |= JOY_LEFT;
    if (digitalRead(PIN_JOY_RIGHT) == LOW) m |= JOY_RIGHT;
    if (digitalRead(PIN_JOY_MID) == LOW) m |= JOY_MID;
    if (digitalRead(PIN_EXIT_BTN) == LOW) m |= JOY_BACK;  // RST do modulo
    JoyEvent e = joy_update(joyState, m, millis());
    if (e != JoyEvent::None) lastInputMs = millis();
    return e;
}

// "Toque" no centro do alvo i (so quando a espera guarda toques).
void focusTap(int i, bool keepTaps) {
    if (!keepTaps || i < 0 || i >= focusN) return;
    uint16_t x, y;
    focus_center(focusT[i], &x, &y);
    latch_put(tapLatch, x, y);
}

void joyHandle(JoyEvent e, bool keepTaps) {
    if (focusN <= 0) return;
    if (e == JoyEvent::Back) {
        focusTap(focusBack, keepTaps);  // RST = voltar, com ou sem cursor (menu: nada)
        return;
    }
    if (focusIdx < 0 || focusIdx >= focusN) {
        // 1o uso: so mostra o cursor, nao seleciona nada
        joyUsed = true;
        focusIdx = 0;
        focusDrawCursor(TFT_YELLOW);
        return;
    }
    joyUsed = true;
    if (e == JoyEvent::Select) {
        focusTap(focusIdx, keepTaps);
        return;
    }
    int next = focus_move(focusT, focusN, focusIdx, e);
    if (next != focusIdx) {
        focusDrawCursor(TFT_BLACK);
        focusIdx = next;
        focusDrawCursor(TFT_YELLOW);
    } else if (e == JoyEvent::Left) {
        focusTap(focusBack, keepTaps);  // nada a esquerda: LFT = voltar
    }
}

// Toque guardado primeiro; senao, le o touch agora.
bool takeTap(uint16_t* x, uint16_t* y) {
    if (latch_take(tapLatch, x, y)) return true;
    return xpt2046_tap(x, y);
}

GpsState gpsCurrentState() {
    return gps_state(gps.passedChecksum(), millis() - gpsLastSentenceMs,
                     gps.location.isValid(), gps.location.age());
}

void loop() {
    gpsPoll();
    uint16_t x = 0, y = 0;
    bool touched = takeTap(&x, &y);
    if (touched) lastInputMs = millis();
    static bool dark = false;
    static uint32_t darkAt = 0;  // lastInputMs ao apagar: mudou = alguem mexeu
    static UIState prevState = STATE_LAUNCHER_MENU;
    if (prevState != currentState) {
        prevState = currentState;
        lastInputMs = millis();
    }

    if (currentState == STATE_LAUNCHER_MENU) {
        if (dark) {
            if (touched || lastInputMs != darkAt) {  // so acende: este toque nao abre nada
                dark = false;
                digitalWrite(PIN_TFT_BL, HIGH);
                lastInputMs = millis();
                tapLatch = TapLatch();
                return;
            }
            // Apagada: so percebe o toque/joystick (sem idle: o joystick moveria o cursor)
            uint32_t start = millis();
            do {
                gpsPoll();
                geoRecTick();
                uint16_t tx, ty;
                if (xpt2046_tap(&tx, &ty)) lastInputMs = millis();
                joyPoll();  // atualiza lastInputMs
                delay(5);
            } while (millis() - start < 55);
            return;
        }
        if (millis() - lastInputMs >= MENU_OFF_MS) {
            dark = true;
            darkAt = lastInputMs;
            digitalWrite(PIN_TFT_BL, LOW);
            return;
        }
        screenPortrait(true);
        focusSet(MENU_TARGETS, MENU_TARGETS_N, -1, true);
        renderMenuFrame();
        if (touched) {
            handleLauncherTouch(x, y);
            idle(200);
        }
        idle(55);
    }
    else if (currentState == STATE_GEO_RUVIEW) {
        runGeoRuViewApp();
    }
    else if (currentState == STATE_HISTORY) {
        runHistoryApp();
    }
    else if (currentState == STATE_RUVIEW) {
        runRuViewApp();
    }
}

void initMatrix() {
    for (int i = 0; i < COLS; i++) {
        dropY[i] = random(-SCREEN_H, 0);
        dropSpeed[i] = random(4, 11);
    }
}

// Limpa o alvo para preto. No sprite usa-se fillSprite (fillScreen do TFT_eSPI usa as
// dimensoes do painel, que createSprite nao ajusta); na tela, fillScreen.
inline void clearTarget(TFT_eSprite& g) { g.fillSprite(TFT_BLACK); }
inline void clearTarget(TFT_eSPI& g)    { g.fillScreen(TFT_BLACK); }

// Avanca e desenha a chuva Matrix no alvo g (tela ou framebuffer). Template para servir
// tanto TFT_eSPI (tela, fallback) quanto TFT_eSprite (framebuffer na PSRAM).
template <typename G>
void renderMatrix(G& g) {
    clearTarget(g);
    g.setTextSize(1);
    for (int i = 0; i < COLS; i++) {
        int px = i * 8;
        // Rastro verde escuro
        g.setTextColor(0x03E0, TFT_BLACK);
        char c1 = (char)random(33, 126);
        g.drawChar(c1, px, dropY[i] - 16);

        // Cabeça verde neon brilhante
        g.setTextColor(0x07E0, TFT_BLACK);
        char c2 = (char)random(33, 126);
        g.drawChar(c2, px, dropY[i]);

        dropY[i] += dropSpeed[i];
        if (dropY[i] > SCREEN_H + 10) {
            dropY[i] = random(-60, 0);
            dropSpeed[i] = random(4, 11);
        }
    }
}

void typeLine(const char* text, uint16_t color, int yPos) {
    tft.setCursor(12, yPos);
    tft.setTextColor(color, TFT_BLACK);
    tft.setTextSize(1);
    for (int i = 0; text[i] != '\0'; i++) {
        tft.print(text[i]);
        idle(18, false); // Efeito de digitação em tempo real
    }
}

uint16_t rfColor(ChipCheck c) {
    if (c == ChipCheck::Ok) return 0x07E0;
    return c == ChipCheck::Absent ? TFT_RED : TFT_YELLOW;
}

// Le o VERSION do CC1101 (0x00/0xFF = nada respondendo).
uint8_t rfReadCc1101Version() {
    spiBus().beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
    digitalWrite(PIN_CC1101_CS, LOW);
    // O CC1101 baixa o MISO quando o oscilador esta pronto.
    uint32_t t0 = millis();
    while (digitalRead(PIN_SPI_MISO) == HIGH && millis() - t0 < 10) {}
    spiBus().transfer(CC1101_READ_VERSION);
    uint8_t v = spiBus().transfer(0x00);
    digitalWrite(PIN_CC1101_CS, HIGH);
    spiBus().endTransaction();
    return v;
}

// Le o SETUP_AW do NRF24L01 (reset = 0x03).
uint8_t rfReadNrf24SetupAw() {
    pinMode(PIN_NRF24_CE, OUTPUT);
    digitalWrite(PIN_NRF24_CE, LOW);
    spiBus().beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
    digitalWrite(PIN_NRF24_CS, LOW);
    spiBus().transfer(NRF24_READ_SETUP_AW);
    uint8_t v = spiBus().transfer(0xFF);
    digitalWrite(PIN_NRF24_CS, HIGH);
    spiBus().endTransaction();
    return v;
}

void runHardwareDiagnostics() {
    tft.fillScreen(TFT_BLACK);
    typeLine("> EXEC POST_DIAGNOSTIC.SH...", 0x07E0, 14);
    idle(250, false);

    // 1. Teste MicroSD
    char sdLine[48];
    ensureSd();
    sd_post_line(sdLine, sizeof(sdLine), hwStatus.sdCard, hwStatus.sdCard ? SD.cardSize() : 0,
                 hwStatus.sdCard ? SD.totalBytes() - SD.usedBytes() : 0);  // a conta pode demorar
    typeLine(sdLine, hwStatus.sdCard ? 0x07E0 : TFT_RED, 38);

    // 2. Teste I2C PN532 (Endereço padrão 0x24)
    Wire.beginTransmission(0x24);
    hwStatus.pn532 = (Wire.endTransmission() == 0);
    typeLine(hwStatus.pn532 ? "[OK]   PN532 NFC/RFID (I2C)" : "[FAIL] PN532 NOT RESPONDING",
             hwStatus.pn532 ? 0x07E0 : TFT_RED, 60);

    // 3. CC1101: le o registrador VERSION pelo SPI
    char rfLine[48];
    uint8_t ccVer = rfReadCc1101Version();
    ChipCheck cc = cc1101_check(ccVer);
    hwStatus.cc1101 = (cc == ChipCheck::Ok);
    if (cc == ChipCheck::Ok) snprintf(rfLine, sizeof(rfLine), "[OK]   CC1101 433MHZ (VER 0x%02X)", ccVer);
    else if (cc == ChipCheck::Absent) snprintf(rfLine, sizeof(rfLine), "[FAIL] CC1101 NAO RESPONDE");
    else snprintf(rfLine, sizeof(rfLine), "[WARN] CC1101 RESPOSTA 0x%02X", ccVer);
    typeLine(rfLine, rfColor(cc), 82);

    // 4. NRF24L01: le o registrador SETUP_AW pelo SPI
    uint8_t aw = rfReadNrf24SetupAw();
    ChipCheck nrf = nrf24_check(aw);
    hwStatus.nrf24 = (nrf == ChipCheck::Ok);
    if (nrf == ChipCheck::Ok) snprintf(rfLine, sizeof(rfLine), "[OK]   NRF24L01+PA+LNA 2.4G");
    else if (nrf == ChipCheck::Absent) snprintf(rfLine, sizeof(rfLine), "[FAIL] NRF24 NAO RESPONDE");
    else snprintf(rfLine, sizeof(rfLine), "[WARN] NRF24 RESPOSTA 0x%02X", aw);
    typeLine(rfLine, rfColor(nrf), 104);

    // 5. Teste UART GPS NEO-M8L: espera uma sentenca NMEA valida (checksum ok).
    // Fix de satelite nao e exigido aqui (pode levar minutos a frio).
    uint32_t checksumBefore = gps.passedChecksum();
    uint32_t gpsStart = millis();
    while (millis() - gpsStart < GPS_POST_WINDOW_MS && gps.passedChecksum() == checksumBefore) {
        gpsPoll();
        delay(10);
    }
    hwStatus.gps = gps.passedChecksum() != checksumBefore;
    typeLine(hwStatus.gps ? "[OK]   GPS NMEA" : "[FAIL] GPS NO DATA",
             hwStatus.gps ? 0x07E0 : TFT_RED, 126);

    // 6. Touch resistivo XPT2046 (detectado no setup)
    typeLine(hwStatus.touch ? "[OK]   TOUCH XPT2046" : "[FAIL] TOUCH XPT2046",
             hwStatus.touch ? 0x07E0 : TFT_RED, 148);

    idle(400, false);
    typeLine("> BOOTING MULTI-BOOT MATRIX UI...", TFT_CYAN, 176);
    idle(900, false);
    tapLatch = TapLatch();

    currentState = STATE_LAUNCHER_MENU;
}

// Barra superior + coluna de itens do launcher, por cima do Matrix, no alvo g.
template <typename G>
void renderMenuChrome(G& g) {
    if (!hwStatus.touch) {
        // Sem touch nao ha como escolher nada: avisa em vez de parecer travado.
        g.setTextDatum(BC_DATUM);
        g.setTextSize(1);
        g.setTextColor(TFT_RED, TFT_BLACK);
        g.drawString("TOUCH NAO RESPONDE - USE O JOYSTICK", SCREEN_CX, SCREEN_H - 2);
    }
    // Barra Superior
    g.fillRect(0, 0, SCREEN_W, 18, TFT_BLACK);
    g.drawFastHLine(0, 18, SCREEN_W, 0x07E0);
    g.setTextDatum(TL_DATUM);
    g.setTextSize(1);
    g.setTextColor(0x07E0);
    g.drawString("ESP32-S3 MULTI-BOOT", 8, 5);
    g.drawRect(SCREEN_W - 30, 4, 22, 10, 0x07E0);
    g.fillRect(SCREEN_W - 28, 6, 16, 6, 0x07E0);

    // Itens sem borda (flutuando sobre o Matrix). Fundo preto na area de cada nome:
    // a chuva nao passa por cima das letras.
    for (int i = 0; i < 4; i++)
        g.fillRect(MENU_TARGETS[i].x, MENU_TARGETS[i].y, MENU_TARGETS[i].w, MENU_TARGETS[i].h, TFT_BLACK);
    auto midY = [](int i) { return MENU_TARGETS[i].y + MENU_TARGETS[i].h / 2; };
    g.setTextDatum(MC_DATUM);
    g.setTextSize(2);
    g.setTextColor(TFT_CYAN);
    g.drawString("BRUCE", SCREEN_CX, midY(0));
    g.setTextColor(0x915F); // Roxo Neon
    g.drawString("GHOST ESP", SCREEN_CX, midY(1));
    g.setTextColor(TFT_RED);
    g.drawString("MARAUDER", SCREEN_CX, midY(2));
    // HACKER MAP / GEO EXPLOIT
    g.setTextSize(1);
    g.drawString("HACKER MAP", SCREEN_CX, midY(3) - 7);
    g.setTextColor(TFT_WHITE);
    g.drawString("GEO EXPLOIT", SCREEN_CX, midY(3) + 7);

    // Nota: Para exibir seus bitmaps RGB565 convertidos pelo tools/convert_icons.py:
    // g.pushImage(32, 24, ICON_WIDTH, ICON_HEIGHT, bruce_icon, CHROMA_KEY_COLOR);

    // Cursor do joystick dentro do proprio quadro (sem desenhar direto na tela: nao pisca)
    if (focusInFrame && focusIdx >= 0 && focusIdx < focusN) {
        const FocusRect& r = focusT[focusIdx];
        g.drawRect(r.x - 3, r.y - 3, r.w + 6, r.h + 6, TFT_YELLOW);
    }
}

// Um quadro do menu. Com framebuffer na PSRAM: compoe fora da tela e envia de uma vez
// (sem flicker). Sem PSRAM (createSprite falhou): desenha direto na tela, como antes.
void renderMenuFrame() {
    if (menuFbReady) {
        renderMatrix(menuFb);
        renderMenuChrome(menuFb);
        menuFb.pushSprite(0, 0);
    } else {
        renderMatrix(tft);
        renderMenuChrome(tft);
    }
}

// Toque so vale sobre o nome (alvo + margem): toque perdido no quadrante nao abre nada.
void handleLauncherTouch(uint16_t x, uint16_t y) {
    int fwIndex = focus_hit(MENU_TARGETS, MENU_TARGETS_N, x, y, MENU_TOUCH_PAD);
    if (fwIndex == 4) runHardwareDiagnostics();  // titulo: diagnostico de hardware (POST)
    else if (fwIndex == 0) launchPartition("app1"); // Bruce
    else if (fwIndex == 1) launchPartition("app2"); // GhostESP
    else if (fwIndex == 2) launchPartition("app3"); // Marauder
    else if (fwIndex == 3) {
        currentState = STATE_GEO_RUVIEW;
    }
}

void launchPartition(const char* label) {
    const esp_partition_t* partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, label);

    tft.fillScreen(TFT_BLACK);
    tft.setTextDatum(MC_DATUM);

    if (partition != NULL) {
        tft.setTextColor(0x07E0);
        tft.drawString("SWITCHING BOOT PARTITION...", SCREEN_CX, SCREEN_CY - 10);
        tft.drawString(label, SCREEN_CX, SCREEN_CY + 10);
        idle(700, false);
        // Falha (ex.: imagem invalida) -> mostra o erro em vez de reiniciar.
        esp_err_t err = esp_ota_set_boot_partition(partition);
        if (err == ESP_OK) esp_restart();
        tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_RED);
        tft.setTextSize(1);
        tft.drawString("IMAGEM INVALIDA NA PARTICAO", SCREEN_CX, SCREEN_CY - 25);
        tft.drawString(esp_err_to_name(err), SCREEN_CX, SCREEN_CY - 5);
        tft.drawString("Regrave o .bin com", SCREEN_CX, SCREEN_CY + 15);
        tft.drawString("tools/flash_firmwares.py", SCREEN_CX, SCREEN_CY + 30);
    } else {
        tft.setTextColor(TFT_RED);
        tft.drawString("PARTITION EMPTY!", SCREEN_CX, SCREEN_CY - 15);
        tft.setTextSize(1);
        tft.drawString("Grave o binario .bin na", SCREEN_CX, SCREEN_CY + 10);
        tft.drawString("particao via esptool", SCREEN_CX, SCREEN_CY + 25);
    }
    idle(1800, false);
    tapLatch = TapLatch();
}

// ---------- Tela Geo: radar, GPS ao vivo e gravacao do trajeto ----------

// Botoes da barra inferior (mesma altura/tamanho do "sair").
const int16_t REC_BTN_X = 4;
const int16_t HIST_BTN_X = 64;  // sem sobrepor a area de toque do REC
const int16_t RV_BTN_X = 124;   // RADAR (RuView)
const int16_t MAP_BTN_X = 184;  // MAPA (mapa ao vivo)

// Gravacao do trajeto no SD
File geoFile;
bool geoRec = false;         // usuario ligou o REC
bool geoFileOpen = false;    // arquivo criado (so no primeiro ponto com fix)
uint32_t geoPoints = 0;
size_t geoBytes = 0;         // bytes mandados para o arquivo (println = texto + 2)
uint32_t geoLastLogMs = 0;
uint32_t geoLastFlushMs = 0;
bool geoRecChanged = false;  // geoRecTick gravou ou parou: a tela Geo redesenha o status
char geoPath[40] = "";
const char* geoErr = nullptr; // mensagem de erro do SD, se houver

// Monta o SD se preciso. Ja montado: confere abrindo a raiz (le o cartao); se falhar,
// o cartao foi tirado ou trocado: desmonta e tenta montar de novo (sem reiniciar).
// Monta a 16 MHz; se falhar, ou se um cartao ja montado parar de responder, a 4 MHz.
constexpr uint32_t SD_HZ = 16000000, SD_HZ_SLOW = 4000000;

bool ensureSd() {
    static bool sdSlow = false;
    if (hwStatus.sdCard) {
        File root = SD.open("/");
        if (root) {
            root.close();
            return true;
        }
        SD.end();
        hwStatus.sdCard = false;
        // Sem marcar lento aqui: o cartao pode ter sido trocado, e o novo merece os 16 MHz.
    }
    uint32_t hz = sdSlow ? SD_HZ_SLOW : SD_HZ;
    hwStatus.sdCard = SD.begin(PIN_SD_CS, spiBus(), hz);
    if (!hwStatus.sdCard && hz != SD_HZ_SLOW) {
        SD.end();
        hz = SD_HZ_SLOW;
        hwStatus.sdCard = SD.begin(PIN_SD_CS, spiBus(), hz);
        sdSlow = hwStatus.sdCard;  // so este cartao nao aguenta 16 MHz: fica nos 4
    } else if (!hwStatus.sdCard) {
        sdSlow = false;  // nem a 4 MHz (sem cartao): a proxima tentativa comeca nos 16
    }
#ifdef MAP_TIMING
    Serial.printf("[tempo] SD %s a %lu Hz\n", hwStatus.sdCard ? "ok" : "falhou", (unsigned long)hz);
#endif
    return hwStatus.sdCard;
}

// Limpa uma faixa horizontal da tela Geo e redesenha grade e radar nela.
void clearGeoBand(int16_t y, int16_t h) {
    tft.setViewport(0, y, 320, h, false);  // recorte: coordenadas continuam absolutas
    tft.fillRect(0, y, 320, h, TFT_BLACK);
    for (int gx = 0; gx < 320; gx += 32) tft.drawFastVLine(gx, y, h, 0x0200);
    for (int gy = 0; gy < 240; gy += 32)
        if (gy >= y && gy < y + h) tft.drawFastHLine(0, gy, 320, 0x0200);
    tft.drawCircle(160, 120, 45, 0x07E0);
    tft.drawCircle(160, 120, 76, 0x03E0);  // 76: nao cruza o texto do GPS (y<=42) nem o do REC (y>=200)
    tft.fillCircle(160, 120, 3, TFT_RED);
    tft.resetViewport();
}

void drawButton(int16_t x, const char* label, uint16_t color) {
    tft.fillRect(x, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, TFT_BLACK);
    tft.drawRect(x, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, color);
    tft.setTextDatum(MC_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(color);
    tft.drawString(label, x + EXIT_BTN_W / 2, GEO_BTN_Y + EXIT_BTN_H / 2);
}

void drawGeoButtons() {
    if (geoRec) drawButton(REC_BTN_X, "PARAR", TFT_RED);
    else drawButton(REC_BTN_X, "REC", 0x07E0);
    drawButton(HIST_BTN_X, "HIST", TFT_CYAN);
    drawButton(RV_BTN_X, "RADAR", TFT_YELLOW);
    drawButton(MAP_BTN_X, "MAPA", TFT_CYAN);
    // "sair" no canto inferior direito (aqui so volta ao menu, sem reiniciar)
    drawExitButton(GEO_EXIT_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, "sair");
    static const FocusRect GEO_TARGETS[] = {
        {REC_BTN_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H},
        {HIST_BTN_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H},
        {RV_BTN_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H},
        {MAP_BTN_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H},
        {GEO_EXIT_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H},
    };
    // Com o REC ligado, LFT/RST nao saem (o "sair" da Geo para a gravacao): so o toque
    // ou o MID no "sair".
    focusSet(GEO_TARGETS, 5, geoRec ? -1 : 4, false);
    focusGridBg = true;
}

// Linha de estado da gravacao, logo acima dos botoes.
void drawRecStatus() {
    char line[64];
    uint16_t color = 0x03E0;
    if (geoErr) {
        snprintf(line, sizeof(line), "REC: %s", geoErr);
        color = TFT_RED;
    } else if (!geoRec) {
        snprintf(line, sizeof(line), "REC: PARADO");
    } else if (!geoFileOpen) {
        snprintf(line, sizeof(line), "REC: AGUARDANDO FIX...");
        color = TFT_YELLOW;
    } else {
        snprintf(line, sizeof(line), "REC: %lu PTS  %s", (unsigned long)geoPoints, geoPath + 5);
        color = TFT_RED;
    }
    clearGeoBand(200, 14);
    tft.setTextDatum(TL_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(color);
    tft.drawString(line, 8, 203);
}

// Cria o arquivo do trajeto (nome pela hora UTC do GPS).
bool geoOpenFile() {
    if (!SD.exists(GEO_LOG_DIR)) SD.mkdir(GEO_LOG_DIR);
    bool timeOk = gps.date.isValid() && gps.time.isValid() && gps.date.year() >= 2020;
    if (timeOk) {
        // Parar e religar o REC no mesmo segundo: "_1", "_2"... Sem isso o nome perderia a data
        // (e anexar ao arquivo antigo duplicaria o cabecalho).
        bool livre = false;
        for (uint16_t k = 0; k < 100 && !livre; k++) {
            geo_log_filename(geoPath, sizeof(geoPath), true, gps.date.year(), gps.date.month(),
                             gps.date.day(), gps.time.hour(), gps.time.minute(), gps.time.second(), 0);
            if (k) geo_log_suffix(geoPath, sizeof(geoPath), k);
            livre = !SD.exists(geoPath);
        }
        timeOk = livre;  // 100 arquivos no mesmo segundo: cai no nome sem hora
    }
    if (!timeOk) {
        for (uint16_t seq = 0; seq < 10000; seq++) {
            geo_log_filename(geoPath, sizeof(geoPath), false, 0, 0, 0, 0, 0, 0, seq);
            if (!SD.exists(geoPath)) break;
        }
    }
    geoFile = SD.open(geoPath, FILE_WRITE);
    if (!geoFile) return false;
    geoFile.println(GEO_LOG_HEADER);
    geoBytes = strlen(GEO_LOG_HEADER) + 2;
    geoFileOpen = true;
    geoPoints = 0;
    geoLastFlushMs = millis();
    return true;
}

void geoRecStop() {
    if (geoFileOpen) {
        geoFile.flush();
        geoFile.close();
    }
    geoFileOpen = false;
    geoRec = false;
}

GeoFilter geoFilter;  // sinal ruim e saltos ficam fora do trajeto

void geoRecStart() {
    geoFilter = GeoFilter();
    geoErr = nullptr;
    if (!ensureSd()) {
        geoErr = "SEM CARTAO SD";
        return;
    }
    geoRec = true;
    geoFileOpen = false;
    geoLastLogMs = 0;
}

// Grava um ponto por segundo enquanto houver fix. Chamado pelo idle() (qualquer tela).
// Retorna true (e marca geoRecChanged) se gravou ou parou por erro.
bool geoRecTick() {
    if (!geoRec || gpsCurrentState() != GpsState::Fix) return false;
    if (geoLastLogMs != 0 && millis() - geoLastLogMs < GEO_LOG_PERIOD_MS) return false;
    geoLastLogMs = millis();
    if (!geo_accept(geoFilter, gps.hdop.isValid(), gps.hdop.hdop(), gps.location.lat(),
                    gps.location.lng(), millis())) return false;
    geoRecChanged = true;
    if (!geoFileOpen && !geoOpenFile()) {
        geoErr = "ERRO AO CRIAR ARQUIVO";
        geoRec = false;
        return true;
    }
    char line[96];
    geo_log_line(line, sizeof(line), gps.time.hour(), gps.time.minute(), gps.time.second(),
                 gps.location.lat(), gps.location.lng(), gps.altitude.meters(),
                 gps.satellites.value(), gps.hdop.hdop());
    if (geoFile.println(line) == 0) {
        geoErr = "ERRO DE ESCRITA NO SD";
        geoRecStop();
        return true;
    }
    geoPoints++;
    geoBytes += strlen(line) + 2;
    if (millis() - geoLastFlushMs >= GEO_LOG_FLUSH_MS) {
        geoFile.flush();
        geoLastFlushMs = millis();
        // println/flush nao acusam cartao tirado ou cheio (nem o position(): com o cartao cheio
        // ele so conta o que chegou la): compara os bytes mandados com o tamanho no cartao.
        if (log_write_failed(geoBytes, geoFile.size())) {
            geoErr = "ERRO DE ESCRITA NO SD";
            geoRecStop();
            return true;
        }
    }
    return true;
}

// "REC" vermelho no titulo do HIST e do RADAR enquanto o trajeto esta sendo gravado.
void drawRecBadge(int16_t y) {
    if (!geoRec) return;
    tft.fillCircle(287, y + 3, 3, TFT_RED);
    tft.setTextDatum(TL_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(TFT_RED);
    tft.drawString("REC", 294, y);
}

// Faixa de texto do GPS na tela Geo (redesenhada ~1x/s).
void drawGpsInfo() {
    char line[64];
    clearGeoBand(18, 26);
    tft.setTextDatum(TL_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(0x07E0);

    GpsState st = gpsCurrentState();
    gps_status_line(line, sizeof(line), st, gps.satellites.isValid(), gps.satellites.value(),
                    gps.time.isValid(), gps.time.hour(), gps.time.minute(), gps.time.second());
    tft.drawString(line, 8, 22);

    if (st == GpsState::Fix)
        snprintf(line, sizeof(line), "LAT %.6f   LON %.6f", gps.location.lat(), gps.location.lng());
    else
        snprintf(line, sizeof(line), "LAT --   LON --");
    tft.drawString(line, 8, 34);
}

void drawGeoScreen() {
    tft.fillScreen(TFT_BLACK);
    clearGeoBand(0, 240);  // grade tatica + radar
    tft.setTextDatum(TL_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(0x07E0);
    tft.drawString("GEO EXPLOIT // RUVIEW RADAR", 8, 8);
    drawGeoButtons();
    drawGpsInfo();
    drawRecStatus();
}

void runGeoRuViewApp() {
    screenPortrait(false);
    drawGeoScreen();
    tapLatch = TapLatch();  // toque duplo no menu nao pode cair num botao desta tela
    uint32_t lastGpsDraw = millis();
    while (currentState == STATE_GEO_RUVIEW) {
        gpsPoll();
        geoRecTick();
        if (geoRecChanged) {
            geoRecChanged = false;
            if (!geoRec) drawGeoButtons();  // parou por erro
            drawRecStatus();
        }
        if (millis() - lastGpsDraw >= 1000) {
            lastGpsDraw = millis();
            drawGpsInfo();
        }
        uint16_t x, y;
        if (takeTap(&x, &y)) {
            if (geoExitHit(x, y)) {
                geoRecStop();
                currentState = STATE_LAUNCHER_MENU;
                break;
            }
            if (geoRectHit(x, y, REC_BTN_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                if (geoRec) geoRecStop();
                else geoRecStart();
                drawGeoButtons();
                drawRecStatus();
            } else if (geoRectHit(x, y, HIST_BTN_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                currentState = STATE_HISTORY;  // o REC continua gravando (idle)
                break;
            } else if (geoRectHit(x, y, RV_BTN_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                currentState = STATE_RUVIEW;   // o REC continua gravando (idle)
                break;
            } else if (geoRectHit(x, y, MAP_BTN_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                runLiveMap();  // o REC continua gravando
                drawGeoScreen();
                tapLatch = TapLatch();
                lastGpsDraw = millis();
            }
        }
        idle(30);
    }
}

// ---------- Historico: varreduras antigas no SD ----------

const int HIST_MAX = 256;           // lista na PSRAM (~20 KB); o MapPoint.file (uint8_t) vai ate 255
const int HIST_MAX_NOPSRAM = 64;
const int HIST_ROWS = 8;
const int16_t HIST_LIST_Y = 24;
const int16_t HIST_ROW_H = 22;
const int16_t HIST_UP_X = 4;
const int16_t HIST_DOWN_X = 64;

struct HistEntry {
    char path[72];
    LogKind kind;
    uint32_t size;
};
HistEntry* histList = nullptr;  // alocada no 1o scanHistory e mantida
int histCap = 0;
int histCount = 0;
int histTop = 0;
bool histTruncated = false;  // havia mais arquivos do que cabe na lista

// Leitor de linhas com buffer (muito mais rapido que ler byte a byte do SD); guarda a
// posicao da linha (lineStart) para o mapa reabrir so a linha de um ponto.
using LineReader = LineReaderT<File>;

void histConsider(File& f) {
    const char* path = f.path();
    // Atalho: sem extensao .csv/.log nem abre (history_classify com cabecalho WiGLE so checa o nome).
    if (history_classify(path, "WigleWifi") == LogKind::None) return;
    char first[96];
    LineReader r(f);
    if (!r.next(first, sizeof(first))) first[0] = '\0';
    LogKind kind = history_classify(path, first);
    if (kind == LogKind::None) return;
    if (strlen(path) >= sizeof(histList[0].path)) return;  // nao cabe: abrir um caminho cortado falharia
    if (histCount >= histCap) histTruncated = true;
    int slot = history_slot(histList, histCount, histCap, path, kind);  // cheia: sai o mais antigo
    if (slot < 0) return;
    if (slot == histCount) histCount++;
    HistEntry& e = histList[slot];
    strcpy(e.path, path);
    e.kind = kind;
    e.size = f.size();
}

// Raiz do SD e subpastas de 1o nivel.
void scanHistory() {
    histCount = 0;
    histTop = 0;
    histTruncated = false;
    if (!histList) {
        histCap = HIST_MAX;
        histList = (HistEntry*)ps_malloc(HIST_MAX * sizeof(HistEntry));
        if (!histList) {
            histCap = HIST_MAX_NOPSRAM;
            histList = (HistEntry*)malloc(HIST_MAX_NOPSRAM * sizeof(HistEntry));
        }
        if (!histList) histCap = 0;
    }
    if (!ensureSd()) return;
    File root = SD.open("/");
    if (!root) return;
    for (File f = root.openNextFile(); f; f = root.openNextFile()) {
        gpsPoll();
        if (f.isDirectory()) {
            for (File g = f.openNextFile(); g; g = f.openNextFile()) {
                gpsPoll();  // pasta com muitos logs: sem isso a UART do GPS transborda
                if (!g.isDirectory()) histConsider(g);
                g.close();
            }
        } else {
            histConsider(f);
        }
        f.close();
    }
    root.close();
    // Ordenacao por insercao (no maximo HIST_MAX itens).
    for (int i = 1; i < histCount; i++) {
        HistEntry tmp = histList[i];
        int j = i - 1;
        while (j >= 0 && history_before(tmp.path, tmp.kind, histList[j].path, histList[j].kind)) {
            histList[j + 1] = histList[j];
            j--;
        }
        histList[j + 1] = tmp;
    }
}

void formatSize(char* out, size_t n, uint32_t bytes) {
    if (bytes < 1024) snprintf(out, n, "%luB", (unsigned long)bytes);
    else if (bytes < 1024UL * 1024) snprintf(out, n, "%luKB", (unsigned long)(bytes / 1024));
    else snprintf(out, n, "%.1fMB", bytes / 1048576.0);
}

void drawHistoryList() {
    tft.fillScreen(TFT_BLACK);
    tft.setTextSize(1);
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(0x07E0);
    char line[64];
    snprintf(line, sizeof(line), "HISTORICO // %d ARQUIVO%s%s", histCount, histCount == 1 ? "" : "S",
             histTruncated ? " (LIMITE)" : "");
    tft.drawString(line, 8, 6);
    drawRecBadge(6);
    tft.drawFastHLine(0, 18, 320, 0x07E0);

    if (!hwStatus.sdCard) {
        tft.setTextColor(TFT_RED);
        tft.drawString("SEM CARTAO SD", 8, 40);
    } else if (histCount == 0) {
        tft.setTextColor(0x03E0);
        tft.drawString("NENHUMA VARREDURA ENCONTRADA.", 8, 40);
        tft.drawString("USE O REC NA TELA GEO PARA GRAVAR.", 8, 56);
    }

    for (int i = 0; i < HIST_ROWS && histTop + i < histCount; i++) {
        const HistEntry& e = histList[histTop + i];
        int16_t y = HIST_LIST_Y + i * HIST_ROW_H;
        bool geo = e.kind == LogKind::GeoTrack;
        tft.setTextDatum(TL_DATUM);
        tft.setTextColor(geo ? 0x07E0 : TFT_CYAN);
        size_t plen = strlen(e.path);
        snprintf(line, sizeof(line), "%s %s", geo ? "[GEO]" : "[WIG]", e.path + (plen > 36 ? plen - 36 : 0));
        tft.drawString(line, 8, y + 7);
        char sz[12];
        formatSize(sz, sizeof(sz), e.size);
        tft.setTextDatum(TR_DATUM);
        tft.drawString(sz, 312, y + 7);
        tft.drawFastHLine(8, y + HIST_ROW_H - 1, 304, 0x0200);
    }

    drawButton(HIST_UP_X, "ACIMA", histTop > 0 ? 0x07E0 : 0x0200);
    drawButton(HIST_DOWN_X, "ABAIXO", histTop + HIST_ROWS < histCount ? 0x07E0 : 0x0200);
    drawExitButton(GEO_EXIT_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, "sair");

    // Alvos: linhas visiveis, ACIMA, ABAIXO e sair (o LFT sem alvo a esquerda = sair)
    static FocusRect histTargets[HIST_ROWS + 3];
    static int histTargetRows = 0;
    int n = 0;
    for (int i = 0; i < HIST_ROWS && histTop + i < histCount; i++)
        histTargets[n++] = {8, (int16_t)(HIST_LIST_Y + i * HIST_ROW_H), 304, HIST_ROW_H - 2};
    // Troca de pagina muda o numero de linhas: o botao focado continua o mesmo botao
    if (focusT == histTargets && focusIdx >= 0) focusIdx = focus_keep_role(focusIdx, histTargetRows, n);
    histTargetRows = n;
    histTargets[n++] = {HIST_UP_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H};
    histTargets[n++] = {HIST_DOWN_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H};
    histTargets[n++] = EXIT_TARGET[0];
    focusSet(histTargets, n, n - 1, false);
}

// Espera o toque em "sair" (o idle guarda o toque no latch; o takeTap o entrega).
void waitExitTap() {
    drawExitButton(GEO_EXIT_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, "sair");
    focusSet(EXIT_TARGET, 1, 0, false);  // MID ou LFT saem
    tapLatch = TapLatch();
    uint16_t x, y;
    while (true) {
        if (takeTap(&x, &y) && geoExitHit(x, y)) break;
        idle(30);
    }
}

// Limite de linhas lidas por passada no detalhe, para arquivos enormes nao travarem a tela.
const uint32_t HIST_DETAIL_MAX_LINES = 40000;

// A cada 64 linhas: le o GPS e deixa o "sair" cancelar a leitura. true = cancelar.
bool histScanTick(uint32_t n) {
    if ((n & 0x3F) != 0) return false;
    gpsPoll();
    JoyEvent je = joyPoll();
    if (je == JoyEvent::Left || je == JoyEvent::Back) return true;  // LFT/RST = voltar tambem cancela
    uint16_t x, y;
    return xpt2046_tap(&x, &y) && geoExitHit(x, y);
}

// Detalhe: le o arquivo (2 passadas: resumo/limites, depois desenho) e espera "sair".
void showHistoryDetail(const HistEntry& e) {
    tft.fillScreen(TFT_BLACK);
    tft.setTextSize(1);
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(0x07E0);
    char line[96];
    snprintf(line, sizeof(line), "%.50s", e.path);
    tft.drawString(line, 8, 4);
    tft.drawString("LENDO...", 8, 18);

    File f = SD.open(e.path);
    if (!f) {
        tft.setTextColor(TFT_RED);
        tft.drawString("ERRO AO ABRIR O ARQUIVO", 8, 32);
        waitExitTap();  // sem resumo nem desenho: eles apagariam a mensagem de erro
        return;
    }

    bool geo = e.kind == LogKind::GeoTrack;
    uint32_t rows = 0, points = 0;
    double dist = 0, prevLat = 0, prevLon = 0;
    char firstT[24] = "--", lastT[24] = "--";
    GeoBox box;
    char buf[256];
    // Colunas de lat/lon: padrao do formato, corrigidas pelo cabecalho "MAC,..." (WiGLE 1.4/1.6).
    HistCols cols = history_default_cols(e.kind);
    bool partial = false;
    {
        LineReader r(f);
        uint32_t lines = 0;
        while (r.next(buf, sizeof(buf))) {
            if (histScanTick(++lines)) { f.close(); return; }  // cancelado pelo "sair"
            if (lines > HIST_DETAIL_MAX_LINES) { partial = true; break; }
            if (strncmp(buf, "MAC,", 4) == 0) {
                history_cols_from_header(buf, &cols);
                continue;
            }
            if (buf[0] == '\0' || strncmp(buf, "utc,", 4) == 0 || strncmp(buf, "WigleWifi", 9) == 0)
                continue;  // cabecalhos e linhas vazias
            rows++;
            double lat, lon;
            if (!history_point(cols, buf, &lat, &lon)) continue;
            if (points > 0 && geo) dist += geo_distance_m(prevLat, prevLon, lat, lon);
            prevLat = lat;
            prevLon = lon;
            points++;
            box_add(box, lat, lon);
            char t[24];
            if (csv_field(buf, geo ? 0 : history_col(3, history_extra(cols, buf)), t, sizeof(t))) {
                if (points == 1) strcpy(firstT, t);
                strcpy(lastT, t);
            }
        }
    }

    tft.fillRect(0, 14, 320, 28, TFT_BLACK);
    tft.setTextColor(0x07E0);
    if (geo) snprintf(line, sizeof(line), "PONTOS: %lu   DISTANCIA: %.2f KM", (unsigned long)points, dist / 1000.0);
    else snprintf(line, sizeof(line), "REDES: %lu   COM POSICAO: %lu", (unsigned long)rows, (unsigned long)points);
    tft.drawString(line, 8, 18);
    snprintf(line, sizeof(line), "INICIO %s   FIM %s%s", firstT, lastT, partial ? " (PARCIAL)" : "");
    tft.drawString(line, 8, 30);

    // Desenho dos pontos
    const int16_t mx = 8, my = 44, mw = 304, mh = 168;
    tft.drawRect(mx - 1, my - 1, mw + 2, mh + 2, 0x0200);
    if (f && box.any) {
        f.seek(0);
        LineReader r(f);
        bool havePrev = false;
        int16_t ppx = 0, ppy = 0;
        uint32_t n = 0;
        while (r.next(buf, sizeof(buf))) {
            if (histScanTick(++n)) { f.close(); return; }  // cancelado pelo "sair"
            if (n > HIST_DETAIL_MAX_LINES) break;
            double lat, lon;
            if (!history_point(cols, buf, &lat, &lon)) continue;
            int16_t px, py;
            if (!box_to_screen(box, lat, lon, mx, my, mw, mh, &px, &py)) continue;
            if (geo) {
                if (havePrev) tft.drawLine(ppx, ppy, px, py, 0x07E0);
                else tft.fillCircle(px, py, 3, TFT_CYAN);  // inicio
                ppx = px;
                ppy = py;
                havePrev = true;
            } else {
                // Rede WiGLE: cor pela forca do sinal; sem RSSI valido, ciano.
                int rssi;
                uint16_t c = TFT_CYAN;
                if (wigle_rssi(buf, history_col(cols.rssi, history_extra(cols, buf)), &rssi)) c = rssi_color(rssi);
                tft.drawPixel(px, py, c);
            }
        }
        if (geo && havePrev) tft.fillCircle(ppx, ppy, 3, TFT_RED);  // fim
    } else if (f) {
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(0x03E0);
        tft.drawString("SEM PONTOS COM POSICAO", mx + mw / 2, my + mh / 2);
    }
    f.close();
    waitExitTap();
}

// ---------- Mapa na analise: quadrados do SD (/mapa) com os pontos por cima ----------
// Os pontos ficam numa lista na PSRAM (alocada ao abrir, liberada ao sair), em pixels do
// zoom 17 com a posicao da linha no arquivo. Cada quadro e montado no menuFb e enviado.

struct MapPoint { int32_t x17, y17; uint32_t off; int8_t rssi; uint8_t file; uint8_t pad[2]; };  // 16 B; file = indice em histList (ao vivo)
MapPoint* mapPts = nullptr;
int mapN = 0;
bool mapPartial = false;
MapView mapView;
LogKind mapKind = LogKind::None;
HistCols mapCols;
File mapFile;            // aberto enquanto o mapa esta na tela (o toque num ponto le a linha)
char mapSum[48];         // resumo do rodape
int16_t* mapSx = nullptr;  // posicao na tela de cada ponto (PSRAM), so para achar o tocado
int16_t* mapSy = nullptr;
int mapPopup = -1;         // ponto com o quadro de informacao aberto (-1 = nenhum)
char mapPop[3][40];
// Os .565 sao big-endian, a mesma ordem do sprite de 16 bpp: copia direta. Se as cores
// sairem trocadas no aparelho, troque para true.
constexpr bool MAP_BYTES_SWAP = false;
const int16_t MAP_ZIN_X = 4, MAP_ZOUT_X = 64;  // 60 px: areas de toque sem sobrepor
const int16_t MAP_DEL_X = 124;
const int16_t MAP_TOP_H = 14, MAP_FOOT_Y = 200;
static const FocusRect MAP_BTN_TARGETS[] = {
    {MAP_ZIN_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H},
    {MAP_ZOUT_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H},
    {MAP_DEL_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H},
    {GEO_EXIT_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H},
};

// Le o arquivo uma vez: pontos, caixa e resumo. 1 = ok, 0 = erro ao abrir, -1 = cancelado.
int mapLoad(const HistEntry& e) {
    mapFile = SD.open(e.path);
    if (!mapFile) return 0;
    mapKind = e.kind;
    bool geo = e.kind == LogKind::GeoTrack;
    mapCols = history_default_cols(e.kind);
    mapN = 0;
    mapPartial = false;
    int32_t minx = INT32_MAX, miny = INT32_MAX, maxx = INT32_MIN, maxy = INT32_MIN;
    uint32_t rows = 0, lines = 0;
    double dist = 0, prevLat = 0, prevLon = 0;
    char firstT[12] = "--", lastT[12] = "--";
    char buf[256];
    LineReader r(mapFile);
    while (r.next(buf, sizeof(buf))) {
        if (histScanTick(++lines)) { mapFile.close(); return -1; }  // "sair"/LFT/RST
        if (strncmp(buf, "MAC,", 4) == 0) { history_cols_from_header(buf, &mapCols); continue; }
        if (buf[0] == '\0' || strncmp(buf, "utc,", 4) == 0 || strncmp(buf, "WigleWifi", 9) == 0) continue;
        rows++;
        double lat, lon;
        if (!history_point(mapCols, buf, &lat, &lon)) continue;
        if (mapN >= MAP_MAX_POINTS) { mapPartial = true; break; }
        MapPoint& p = mapPts[mapN++];
        map_px17(lon, lat, &p.x17, &p.y17);
        p.off = r.lineStart;
        int rs;
        p.rssi = (!geo && wigle_rssi(buf, history_col(mapCols.rssi, history_extra(mapCols, buf)), &rs)) ? rs : 0;
        if (p.x17 < minx) minx = p.x17;
        if (p.x17 > maxx) maxx = p.x17;
        if (p.y17 < miny) miny = p.y17;
        if (p.y17 > maxy) maxy = p.y17;
        if (geo) {
            if (mapN > 1) dist += geo_distance_m(prevLat, prevLon, lat, lon);
            prevLat = lat;
            prevLon = lon;
            char t[12];
            if (csv_field(buf, 0, t, sizeof(t))) {
                if (mapN == 1) strcpy(firstT, t);
                strcpy(lastT, t);
            }
        }
    }
    if (geo) snprintf(mapSum, sizeof(mapSum), "%.2f KM  %s>%s", dist / 1000.0, firstT, lastT);
    else snprintf(mapSum, sizeof(mapSum), "REDES %lu  COM POS %d", (unsigned long)rows, mapN);
    if (mapN > 0) {
        mapView.z = map_fit(minx, miny, maxx, maxy, MAP_FIT_W, MAP_FIT_H);
        mapView.cx17 = minx + (maxx - minx) / 2;
        mapView.cy17 = miny + (maxy - miny) / 2;
    } else {
        map_px17(-46.6333, -23.5505, &mapView.cx17, &mapView.cy17);  // centro de SP
        mapView.z = MAP_ZMIN;
    }
    return 1;
}

// Quadrados do SD no sprite; quadrado ausente = preto com a grade da tela Geo.
void mapDrawTiles() {
#ifdef MAP_TIMING
    uint32_t t0 = millis();
#endif
    static TileBlit blits[9];
    int n = map_blits(mapView, 320, 240, blits, 9);
    uint8_t* fb = (uint8_t*)menuFb.getPointer();
    char path[40];
    for (int i = 0; i < n; i++) {
        const TileBlit& b = blits[i];
        File t;
        if (b.tx >= 0 && b.ty >= 0) {
            map_tile_path(path, sizeof(path), mapView.z, b.tx, b.ty);
            t = SD.open(path);
        }
        if (!t) {
            menuFb.fillRect(b.dx, b.dy, b.w, b.h, TFT_BLACK);
            for (int gx = (b.dx + 31) / 32 * 32; gx < b.dx + b.w; gx += 32) menuFb.drawFastVLine(gx, b.dy, b.h, 0x0200);
            for (int gy = (b.dy + 31) / 32 * 32; gy < b.dy + b.h; gy += 32) menuFb.drawFastHLine(b.dx, gy, b.w, 0x0200);
            continue;
        }
        for (int r = 0; r < b.h; r++) {
            uint8_t* dst = fb + ((uint32_t)(b.dy + r) * 320 + b.dx) * 2;
            t.seek((uint32_t)(b.sy + r) * 512 + b.sx * 2);
            if (t.read(dst, b.w * 2) != b.w * 2) memset(dst, 0, b.w * 2);
            if (MAP_BYTES_SWAP)
                for (int k = 0; k < b.w * 2; k += 2) { uint8_t c = dst[k]; dst[k] = dst[k + 1]; dst[k + 1] = c; }
        }
        t.close();
        gpsPoll();
    }
#ifdef MAP_TIMING
    Serial.printf("[tempo] mapa %lu ms\n", (unsigned long)(millis() - t0));
#endif
}

void mapButton(int16_t x, const char* label, uint16_t color) {
    menuFb.fillRect(x, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, TFT_BLACK);
    menuFb.drawRect(x, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, color);
    menuFb.setTextDatum(MC_DATUM);
    menuFb.setTextColor(color);
    menuFb.drawString(label, x + EXIT_BTN_W / 2, GEO_BTN_Y + EXIT_BTN_H / 2);
}

// Redes (quadrados 3x3 na cor do RSSI com borda preta; sem RSSI, ciano).
void mapDrawNets(const MapPoint* p, int n) {
    int16_t sx, sy;
    for (int i = 0; i < n; i++)
        if (map_to_screen(mapView, p[i].x17, p[i].y17, 320, 240, &sx, &sy)) {
            menuFb.fillRect(sx - 2, sy - 2, 5, 5, TFT_BLACK);  // borda: o verde nao some nas avenidas
            menuFb.fillRect(sx - 1, sy - 1, 3, 3, p[i].rssi ? rssi_color(p[i].rssi) : TFT_CYAN);
        }
}

// Quadro de informacao (mapPop[0..2]) ao lado do ponto (sx, sy), dentro da area do mapa.
void mapDrawPopupAt(int16_t sx, int16_t sy) {
    menuFb.setTextSize(1);
    menuFb.drawCircle(sx, sy, 5, TFT_CYAN);
    int nl = mapPop[2][0] ? 3 : 2;
    int16_t w = 0;
    for (int k = 0; k < nl; k++) { int16_t tw = strlen(mapPop[k]) * 6; if (tw > w) w = tw; }
    w += 8;
    int16_t h = nl * 10 + 6;
    int16_t bx = sx + 9 + w <= 318 ? sx + 9 : sx - 9 - w;
    if (bx < 2) bx = 2;
    int16_t by = sy - h / 2;
    if (by < MAP_TOP_H + 2) by = MAP_TOP_H + 2;
    if (by > MAP_FOOT_Y - h - 2) by = MAP_FOOT_Y - h - 2;
    menuFb.fillRect(bx, by, w, h, TFT_BLACK);
    menuFb.drawRect(bx, by, w, h, TFT_CYAN);
    menuFb.setTextDatum(TL_DATUM);
    for (int k = 0; k < nl; k++) {
        menuFb.setTextColor(k == 0 ? TFT_WHITE : TFT_CYAN);
        menuFb.drawString(mapPop[k], bx + 4, by + 4 + k * 10);
    }
}

void mapDrawCross() {
    menuFb.drawFastHLine(157, 120, 7, TFT_YELLOW);
    menuFb.drawFastVLine(160, 117, 7, TFT_YELLOW);
}

// Barra superior com o titulo e o badge do REC.
void mapDrawTop(const char* title) {
    menuFb.setTextSize(1);
    menuFb.fillRect(0, 0, 320, MAP_TOP_H, TFT_BLACK);
    menuFb.setTextDatum(TL_DATUM);
    menuFb.setTextColor(0x07E0);
    menuFb.drawString(title, 4, 3);
    if (geoRec) {
        menuFb.fillCircle(287, 6, 3, TFT_RED);
        menuFb.setTextColor(TFT_RED);
        menuFb.drawString("REC", 294, 3);
    }
}

// Faixa do rodape: resumo a esquerda e o credito do mapa a direita (os botoes vem depois).
void mapDrawFoot(const char* sum, bool credit) {
    menuFb.setTextSize(1);
    menuFb.fillRect(0, MAP_FOOT_Y, 320, 240 - MAP_FOOT_Y, TFT_BLACK);
    menuFb.setTextDatum(TL_DATUM);
    menuFb.setTextColor(0x03E0);
    menuFb.drawString(sum, 4, 204);
    if (credit) {
        menuFb.setTextDatum(TR_DATUM);
        menuFb.drawString("(c) OpenStreetMap", 316, 206);
    }
}

// Monta o quadro da analise: quadrados, pontos, mira (cursor), barras e botoes; envia.
void mapDrawFrame(const HistEntry& e, bool cursor) {
    mapDrawTiles();
    int16_t sx, sy;
    if (mapKind == LogKind::GeoTrack) {
        // Trajeto em magenta com borda escura (2 passadas): verde sumiria nas avenidas.
        for (int pass = 0; pass < 2; pass++) {
            bool havePrev = false;
            int16_t px = 0, py = 0;
            for (int i = 0; i < mapN; i++) {
                bool vis = map_to_screen(mapView, mapPts[i].x17, mapPts[i].y17, 320, 240, &sx, &sy);
                if (vis && havePrev) {
                    if (pass == 0) {
                        menuFb.drawLine(px - 1, py, sx - 1, sy, TFT_BLACK);
                        menuFb.drawLine(px + 1, py, sx + 1, sy, TFT_BLACK);
                        menuFb.drawLine(px, py - 1, sx, sy - 1, TFT_BLACK);
                        menuFb.drawLine(px, py + 1, sx, sy + 1, TFT_BLACK);
                    } else {
                        menuFb.drawLine(px, py, sx, sy, TFT_MAGENTA);
                    }
                }
                havePrev = vis;
                px = sx;
                py = sy;
            }
        }
        if (mapN > 0) {
            if (map_to_screen(mapView, mapPts[0].x17, mapPts[0].y17, 320, 240, &sx, &sy)) {
                menuFb.fillCircle(sx, sy, 4, TFT_BLACK);
                menuFb.fillCircle(sx, sy, 3, TFT_CYAN);
            }
            if (map_to_screen(mapView, mapPts[mapN - 1].x17, mapPts[mapN - 1].y17, 320, 240, &sx, &sy)) {
                menuFb.fillCircle(sx, sy, 4, TFT_BLACK);
                menuFb.fillCircle(sx, sy, 3, TFT_RED);
            }
        }
    } else {
        mapDrawNets(mapPts, mapN);
    }
    if (mapPopup >= 0 && map_to_screen(mapView, mapPts[mapPopup].x17, mapPts[mapPopup].y17, 320, 240, &sx, &sy))
        mapDrawPopupAt(sx, sy);
    if (mapN == 0) {
        menuFb.setTextDatum(MC_DATUM);
        menuFb.setTextColor(TFT_YELLOW, TFT_BLACK);
        menuFb.drawString("SEM PONTOS COM POSICAO", 160, 110);
    }
    if (cursor) mapDrawCross();
    const char* name = strrchr(e.path, '/');
    name = name ? name + 1 : e.path;
    char line[64];
    snprintf(line, sizeof(line), "MAPA // %.16s  %d PTS  Z%u%s", name, mapN, (unsigned)mapView.z,
             mapPartial ? " PARCIAL" : "");
    mapDrawTop(line);
    mapDrawFoot(mapSum, true);
    mapButton(MAP_ZIN_X, "+", mapView.z < MAP_ZMAX ? 0x07E0 : 0x0200);
    mapButton(MAP_ZOUT_X, "-", mapView.z > MAP_ZMIN ? 0x07E0 : 0x0200);
    mapButton(MAP_DEL_X, "APAGAR", TFT_RED);
    mapButton(GEO_EXIT_X, "sair", 0x07E0);
    menuFb.pushSprite(0, 0);
}

void mapFree() {
    if (mapFile) mapFile.close();
    free(mapPts);
    free(mapSx);
    mapPts = nullptr;
    mapSx = mapSy = nullptr;
    mapN = 0;
}

// Ponto de p[0..n) mais proximo de (tx, ty) na vista atual, dentro do raio; -1 se nenhum.
// Usa mapSx/mapSy (pelo menos n posicoes).
int mapPick(const MapPoint* p, int n, int16_t tx, int16_t ty, int16_t radius) {
    for (int i = 0; i < n; i++)
        if (!map_to_screen(mapView, p[i].x17, p[i].y17, 320, 240, &mapSx[i], &mapSy[i]))
            mapSx[i] = mapSy[i] = -20000;  // fora da vista: longe de qualquer toque
    return map_nearest(mapSx, mapSy, n, tx, ty, radius);
}

// Le so a linha em 'off' de f e monta mapPop. Falso se a linha nao confere.
bool mapReadPopup(File& f, uint32_t off, LogKind kind, const HistCols& cols) {
    if (!f || !f.seek(off)) return false;
    LineReader r(f, off);
    char buf[256];
    if (!r.next(buf, sizeof(buf))) return false;
    mapPop[2][0] = '\0';
    return kind == LogKind::GeoTrack ? map_popup_geo(buf, mapPop[0], mapPop[1], sizeof(mapPop[0]))
                                     : map_popup_wigle(cols, buf, mapPop[0], mapPop[1], mapPop[2], sizeof(mapPop[0]));
}

// Quadro do ponto i da analise. -1 fecha o quadro.
void mapOpenPopup(int i) {
    mapPopup = (i >= 0 && mapReadPopup(mapFile, mapPts[i].off, mapKind, mapCols)) ? i : -1;
}

// ---- Entrada do mapa (analise e ao vivo): dedo e joystick ----
// Dedo: arrastar move o mapa; toque vira Tap. Joystick: setas movem 1/4 da tela; MID (ao
// soltar) = Center; MID segurado alterna mapa <-> botoes (nos botoes o joystick funciona como
// nas outras telas e o MID vira Tap pelo latch); RST = Quit.
struct MapIn { DragState drag; bool buttons = false; bool midPending = false; };
enum class MapEv : uint8_t { None, Redraw, Pan, Tap, Center, Quit };

// Espera o dedo que abriu a tela sair (soltar nao pode virar toque) e limpa o latch. No maximo
// MAP_RELEASE_MS: um touch com defeito ("sempre apertado") nao prende a tela.
constexpr uint32_t MAP_RELEASE_MS = 3000;
void mapInputStart() {
    uint16_t x, y;
    uint32_t start = millis();
    while (xpt2046_read(&x, &y) && millis() - start < MAP_RELEASE_MS) { gpsPoll(); geoRecTick(); delay(10); }
    tapLatch = TapLatch();
}

MapEv mapInput(MapIn& in, uint16_t* tx, uint16_t* ty) {
    uint16_t x, y;
    TouchSample ts = xpt2046_sample(&x, &y);
    if (ts != TouchSample::Error) {
        DragOut o = drag_update(in.drag, ts == TouchSample::Down, x, y);
        if (o.ev == DragEv::Move) { map_pan(mapView, o.dx, o.dy); return MapEv::Pan; }
        if (o.ev == DragEv::Tap) { *tx = o.x; *ty = o.y; return MapEv::Tap; }
    }
    if (latch_take(tapLatch, tx, ty)) return MapEv::Tap;  // MID no modo botoes

    JoyEvent je = joyPoll();
    if (je == JoyEvent::Select) { in.midPending = true; je = JoyEvent::None; }
    if (joy_hold(joyState, JOY_MID, millis(), MAP_HOLD_MS)) {
        in.midPending = false;
        in.buttons = !in.buttons;
        joyUsed = true;
        if (in.buttons && focusIdx < 0) focusIdx = 0;
        return MapEv::Redraw;
    }
    if (in.midPending && joyState.stable != JOY_MID) { in.midPending = false; je = JoyEvent::Select; }
    if (je == JoyEvent::None) return MapEv::None;
    if (je == JoyEvent::Back) return MapEv::Quit;
    if (in.buttons) { joyHandle(je, true); return MapEv::None; }
    if (!joyUsed) { joyUsed = true; return MapEv::Redraw; }  // 1o uso: so mostra a mira
    if (je == JoyEvent::Select) return MapEv::Center;
    int16_t dx = je == JoyEvent::Left ? 80 : je == JoyEvent::Right ? -80 : 0;
    int16_t dy = je == JoyEvent::Up ? 60 : je == JoyEvent::Down ? -60 : 0;
    map_pan(mapView, dx, dy);
    return MapEv::Pan;
}

// Toque na analise. true = sair.
bool mapHandleTap(uint16_t x, uint16_t y) {
    if (geoExitHit(x, y)) return true;
    if (geoRectHit(x, y, MAP_ZIN_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) map_zoom(mapView, +1);
    else if (geoRectHit(x, y, MAP_ZOUT_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) map_zoom(mapView, -1);
    else if (y >= MAP_TOP_H && y < MAP_FOOT_Y) mapOpenPopup(mapPick(mapPts, mapN, x, y, MAP_TAP_RADIUS));
    return false;
}

// Pergunta antes de apagar. So o toque (ou MID) em SIM confirma; NAO comeca selecionado e
// sair/LFT/RST valem NAO. Os botoes ficam longe do APAGAR: toque repetido nao confirma.
bool askDelete(const char* path) {
    static const FocusRect T[] = {{60, 134, 80, 26}, {180, 134, 80, 26}};  // NAO, SIM
    tft.fillRect(20, 70, 280, 104, TFT_BLACK);
    tft.drawRect(20, 70, 280, 104, TFT_RED);
    tft.setTextSize(1);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_RED);
    tft.drawString("APAGAR ESTE ARQUIVO?", 160, 86);
    tft.setTextColor(0x07E0);
    size_t len = strlen(path);
    tft.drawString(path + (len > 42 ? len - 42 : 0), 160, 108);
    const char* label[] = {"NAO", "SIM"};
    for (int i = 0; i < 2; i++) {
        tft.drawRect(T[i].x, T[i].y, T[i].w, T[i].h, i ? TFT_RED : 0x07E0);
        tft.setTextColor(i ? TFT_RED : 0x07E0);
        tft.drawString(label[i], T[i].x + T[i].w / 2, T[i].y + T[i].h / 2);
    }
    focusSet(T, 2, 0, false);
    mapInputStart();
    uint16_t x, y;
    while (true) {
        if (takeTap(&x, &y)) {
            int hit = focus_hit(T, 2, x, y, 4);
            if (hit == 1) return true;
            if (hit == 0 || geoExitHit(x, y)) return false;
        }
        idle(30);
    }
}

// Botao APAGAR do mapa. true = apagou.
bool mapDelete(const char* path) {
    const char* msg = nullptr;
    if (geoRec && geoFileOpen && strcmp(path, geoPath) == 0) msg = "EM GRAVACAO";
    else if (!askDelete(path)) return false;
    else {
        mapFile.close();
        if (SD.remove(path)) return true;
        msg = "ERRO AO APAGAR";
        mapFile = SD.open(path);  // o mapa continua aberto
    }
    tft.fillRect(60, 100, 200, 30, TFT_BLACK);
    tft.drawRect(60, 100, 200, 30, TFT_RED);
    tft.setTextDatum(MC_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(TFT_RED);
    tft.drawString(msg, 160, 115);
    idle(1500, false);
    return false;
}

// Abre o mapa de um arquivo do Historico. true = o arquivo foi apagado. Sem PSRAM (sem sprite ou sem memoria para os
// pontos): o detalhe antigo, sem mapa. Entrada: veja mapInput.
bool runMapView(const HistEntry& e) {
    if (menuFbReady) {
        mapPts = (MapPoint*)ps_malloc(MAP_MAX_POINTS * sizeof(MapPoint));
        mapSx = (int16_t*)ps_malloc(MAP_MAX_POINTS * 2 * sizeof(int16_t));
        mapSy = mapSx ? mapSx + MAP_MAX_POINTS : nullptr;
    }
    if (!mapPts || !mapSx) { mapFree(); showHistoryDetail(e); return false; }
    tft.fillScreen(TFT_BLACK);
    tft.setTextSize(1);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(0x07E0);
    tft.drawString("LENDO...", 160, 120);
    mapPopup = -1;
    int st = mapLoad(e);
    if (st == 0) {
        tft.setTextColor(TFT_RED);
        tft.drawString("ERRO AO ABRIR O ARQUIVO", 160, 140);
        mapFree();
        waitExitTap();
        return false;
    }
    if (st < 0) { mapFree(); return false; }

    MapIn in;
    bool deleted = false;
    focusSet(MAP_BTN_TARGETS, 4, 3, false);  // antes do quadro: o quadro cobre o cursor
    mapInputStart();
    bool dirty = true;
    uint32_t lastDraw = 0;
    while (true) {
        gpsPoll();
        geoRecTick();
        uint16_t x, y;
        MapEv ev = mapInput(in, &x, &y);
        if (ev == MapEv::Quit) break;
        if (ev == MapEv::Tap) {
            if (geoRectHit(x, y, MAP_DEL_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                if (mapDelete(e.path)) { deleted = true; break; }
                focusSet(MAP_BTN_TARGETS, 4, 3, false);
                in = MapIn();
                mapInputStart();
            } else if (mapHandleTap(x, y)) break;
        } else if (ev == MapEv::Center) {
            mapOpenPopup(mapPick(mapPts, mapN, 160, 120, 20));
        } else if (ev == MapEv::Pan) {
            mapPopup = -1;
        }
        if (ev != MapEv::None) dirty = true;
        // Arrastando: redesenha no maximo a cada 80 ms; ao soltar, uma vez.
        if (dirty && (!in.drag.dragging || millis() - lastDraw >= 80)) {
            mapDrawFrame(e, joyUsed && !in.buttons);
            if (in.buttons) focusDrawCursor(TFT_YELLOW);
            lastDraw = millis();
            dirty = false;
        }
        delay(10);
    }
    mapFree();
    return deleted;
}

// ---------- Mapa ao vivo (Geo > MAPA): segue o GPS, trajeto e redes antigas no raio ----------
constexpr int LIVE_MAX_OLD = 50000;
constexpr int LIVE_TRAIL_MAX = 5000;
constexpr double LIVE_OLD_RADIUS_M = 3000.0;
constexpr double LIVE_RELOAD_M = 1500.0;
constexpr double LIVE_ARROW_KMH = 3.0;
const int16_t LIVE_REC_X = 124, LIVE_CTR_X = 184;
static const FocusRect LIVE_TARGETS[] = {
    {MAP_ZIN_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H},
    {MAP_ZOUT_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H},
    {LIVE_REC_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H},
    {LIVE_CTR_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H},
    {GEO_EXIT_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H},
};

MapPoint* liveOld = nullptr;   // redes antigas no raio (PSRAM)
int liveOldN = 0;
bool liveOldPartial = false;
int liveOldDrawn = 0;          // quantas ja tem posicao de tela (as lidas depois do desenho, nao)
LiveSquare liveSq = {};        // quadrado da carga atual (ou da ultima)
LiveSquare liveSqOld = {};     // o da carga anterior: o que ele cobre ja esta na lista
bool liveOldLoaded = false;    // ja comecou alguma carga nesta abertura do mapa
bool liveLoading = false;
bool liveLoadBad = false;      // arquivo que nao abriu, leitura cortada ou lista cheia
int liveLoadFile = -1;         // indice em histList do arquivo em leitura
int liveLoadK = 0, liveLoadTotal = 0;
uint32_t liveLoadSize = 0;     // tamanho do arquivo ao abrir (sem cartao, o size() viraria 0)
uint32_t liveLoadAt = 0;       // ultimo redesenho pedido pela carga
constexpr uint32_t LIVE_LOAD_MS = 8;  // leitura por volta do laco
File liveFile;
LineReader liveRd(liveFile);
HistCols liveCols;
#ifdef MAP_TIMING
uint32_t liveLoadT0 = 0;
#endif
int32_t* liveTrailBuf = nullptr;
MapTrail liveTrail;
bool liveFollow = true;
bool livePopOn = false;        // quadro de informacao aberto, no ponto (livePopX, livePopY)
int32_t livePopX = 0, livePopY = 0;

// Wi-Fi ao vivo: so liga nesta tela. Varredura assincrona a cada LIVE_SCAN_MS.
constexpr int LIVE_MAX_NETS = 2000;
constexpr uint32_t LIVE_SCAN_MS = 5000;
LiveNet* liveNets = nullptr;   // redes vistas agora (PSRAM)
int liveNetsN = 0;
bool liveNetsFull = false;
bool liveScanning = false;
uint32_t liveScanAt = 0;
File wigFile;                  // /geo/wifi_*.csv, so com o REC ligado
bool wigOpen = false;
size_t wigBytes = 0;           // como o geoBytes
uint32_t wigFlushMs = 0;
const char* wigErr = nullptr;

void liveWifiStop() {
    WiFi.scanDelete();
    WiFi.mode(WIFI_OFF);
    liveScanning = false;
}

void wigClose() {
    if (wigOpen) {
        wigFile.flush();
        wigFile.close();
    }
    wigOpen = false;
}

bool wigOpenFile() {
    if (!SD.exists(GEO_LOG_DIR)) SD.mkdir(GEO_LOG_DIR);
    char p[48];
    wigle_filename(p, sizeof(p), gps.date.year(), gps.date.month(), gps.date.day(), gps.time.hour(),
                   gps.time.minute(), gps.time.second());
    for (int k = 1; SD.exists(p) && k < 100; k++) {  // mesmo segundo: _1, _2...
        wigle_filename(p, sizeof(p), gps.date.year(), gps.date.month(), gps.date.day(), gps.time.hour(),
                       gps.time.minute(), gps.time.second());
        size_t l = strlen(p) - 4;
        snprintf(p + l, sizeof(p) - l, "_%d.csv", k);
    }
    wigFile = SD.open(p, FILE_WRITE);
    if (!wigFile) return false;
    wigFile.println(WIGLE_PRE_HEADER);
    wigFile.println(WIGLE_COL_HEADER);
    wigBytes = strlen(WIGLE_PRE_HEADER) + strlen(WIGLE_COL_HEADER) + 4;
    wigOpen = true;
    wigFlushMs = millis();
    return true;
}

// Dispara/colhe a varredura. Com fix, guarda as redes na posicao atual e, com o REC, grava
// cada uma no WiGLE. true = chegou uma varredura (redesenhar).
bool liveWifiTick(bool fix, int32_t gx, int32_t gy) {
    if (wigOpen && !geoRec) wigClose();  // REC parou
    if (!liveScanning) {
        if (millis() - liveScanAt >= LIVE_SCAN_MS) {
            WiFi.scanNetworks(true, true);  // assincrona, com as ocultas; ativa (como os apps WiGLE)
            liveScanning = true;
            liveScanAt = millis();
        }
        return false;
    }
    int16_t n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return false;
    liveScanning = false;
    if (n <= 0) { WiFi.scanDelete(); return false; }
    bool dateOk = gps.date.isValid() && gps.date.year() >= 2020;
    bool log = fix && dateOk && geoRec && !wigErr;
    if (log && !wigOpen && !wigOpenFile()) { wigErr = "ERRO WIFI LOG"; log = false; }
    char t[24], line[192];
    if (log) wigle_time(t, sizeof(t), gps.date.year(), gps.date.month(), gps.date.day(), gps.time.hour(),
                        gps.time.minute(), gps.time.second());
    for (int i = 0; fix && i < n; i++) {
        const wifi_ap_record_t* ap = (const wifi_ap_record_t*)WiFi.getScanInfoByIndex(i);
        if (!ap) continue;
        const char* ssid = (const char*)ap->ssid;
        bool gravar = true;
        if (live_upsert(liveNets, &liveNetsN, LIVE_MAX_NETS, ap->bssid, ssid, ap->rssi, ap->primary,
                        (uint8_t)ap->authmode, gx, gy, &gravar) < 0)
            liveNetsFull = true;
        // So grava o que traz informacao nova: a 1a vez da rede e quando o sinal melhora.
        if (log && gravar) {
            wigle_line(line, sizeof(line), ap->bssid, ssid, (uint8_t)ap->authmode, t, ap->primary, ap->rssi,
                       gps.location.lat(), gps.location.lng(), gps.altitude.meters(), gps.hdop.hdop() * 5.0);
            wigBytes += strlen(line) + 2;
            if (wigFile.println(line) == 0) { wigErr = "ERRO WIFI LOG"; wigClose(); log = false; }
        }
    }
    if (wigOpen && millis() - wigFlushMs >= GEO_LOG_FLUSH_MS) {
        wigFile.flush();
        wigFlushMs = millis();
        if (log_write_failed(wigBytes, wigFile.size())) { wigErr = "ERRO WIFI LOG"; wigClose(); }
    }
    WiFi.scanDelete();
    return fix;
}

// Rede ao vivo mais proxima de (x, y); -1 se nenhuma. Usa mapSx/mapSy.
int liveNetPick(int16_t x, int16_t y, int16_t radius) {
    for (int i = 0; i < liveNetsN; i++)
        if (!map_to_screen(mapView, liveNets[i].x17, liveNets[i].y17, 320, 240, &mapSx[i], &mapSy[i]))
            mapSx[i] = mapSy[i] = -20000;
    return map_nearest(mapSx, mapSy, liveNetsN, x, y, radius);
}

void liveExit() {
    liveWifiStop();
    wigClose();
    liveFile.close();
    liveLoading = false;
    liveSq = LiveSquare();
    liveOldDrawn = 0;
    free(liveNets);
    liveNets = nullptr;
    liveNetsN = 0;
    liveNetsFull = false;
    free(liveOld);
    free(liveTrailBuf);
    free(mapSx);
    liveOld = nullptr;
    liveTrailBuf = nullptr;
    mapSx = mapSy = nullptr;
    liveOldN = 0;
    liveTrail = MapTrail();
    livePopOn = false;
}

// Comeca a carga das redes antigas num quadrado de LIVE_OLD_RADIUS_M em volta de (cx, cy).
// A leitura e feita aos poucos pelo liveLoadTick: o mapa e o REC continuam.
void liveLoadStart(int32_t cx, int32_t cy, double lat) {
    liveSqOld = liveSq;
    liveSq = {cx, cy, map_radius_px17(lat, LIVE_OLD_RADIUS_M), false};
    liveOldN = live_prune(liveOld, liveOldN, liveSq, liveSqOld);
    liveOldDrawn = 0;  // a lista mudou de ordem: so vale tocar depois do proximo desenho
    liveOldPartial = false;
    liveLoadBad = false;
    liveLoadFile = -1;
    liveLoadK = liveLoadTotal = 0;
    for (int i = 0; i < histCount; i++) if (histList[i].kind == LogKind::Wigle) liveLoadTotal++;
    liveOldLoaded = true;
    liveLoading = true;
    liveLoadAt = millis();
#ifdef MAP_TIMING
    liveLoadT0 = millis();
#endif
}

// Abre o proximo arquivo WiGLE. Falso = nao ha mais.
bool liveLoadNext() {
    while (++liveLoadFile < histCount) {
        if (histList[liveLoadFile].kind != LogKind::Wigle) continue;
        liveLoadK++;
        liveFile = SD.open(histList[liveLoadFile].path);
        if (!liveFile) { liveLoadBad = true; continue; }
        liveLoadSize = liveFile.size();
        liveRd.pos = liveRd.len = 0;
        liveRd.at = liveRd.lineStart = 0;
        liveCols = history_default_cols(LogKind::Wigle);
        return true;
    }
    return false;
}

// Uma linha do arquivo aberto -> lista, se for uma rede da parte nova do quadrado.
void liveLoadLine(const char* buf) {
    if (strncmp(buf, "MAC,", 4) == 0) { history_cols_from_header(buf, &liveCols); return; }
    double la, lo;
    if (!history_point(liveCols, buf, &la, &lo)) return;
    int32_t x, y;
    map_px17(lo, la, &x, &y);
    if (!live_add(liveSq, liveSqOld, x, y)) return;
    if (liveOldN >= LIVE_MAX_OLD) { liveOldPartial = true; return; }
    MapPoint& p = liveOld[liveOldN++];
    p.x17 = x;
    p.y17 = y;
    p.off = liveRd.lineStart;
    p.file = (uint8_t)liveLoadFile;
    int rs;
    p.rssi = wigle_rssi(buf, history_col(liveCols.rssi, history_extra(liveCols, buf)), &rs) ? rs : 0;
}

// Le por ate LIVE_LOAD_MS. Verdadeiro = redesenhar (1x por segundo e no fim da carga).
bool liveLoadTick() {
    if (!liveLoading) return false;
    uint32_t t0 = millis();
    char buf[256];
    while (millis() - t0 < LIVE_LOAD_MS) {
        if (liveOldPartial || (!liveFile && !liveLoadNext())) {
            liveFile.close();
            liveSq.valid = !liveLoadBad && !liveOldPartial;
            if (liveLoadBad) liveOldPartial = true;  // mostra PARCIAL
            liveLoading = false;
#ifdef MAP_TIMING
            Serial.printf("[tempo] redes %d em %lu ms\n", liveOldN, (unsigned long)(millis() - liveLoadT0));
#endif
            return true;
        }
        for (int k = 0; k < 8 && !liveOldPartial; k++) {
            if (!liveRd.next(buf, sizeof(buf))) {
                if (liveRd.at < liveLoadSize) liveLoadBad = true;  // cartao tirado no meio
                liveFile.close();
                break;
            }
            liveLoadLine(buf);
        }
    }
    if (millis() - liveLoadAt < 1000) return false;
    liveLoadAt = millis();
    return true;
}

// Quadro de uma rede antiga: reabre o arquivo dela, le as colunas do cabecalho e a linha.
void liveOldPopup(int i) {
    livePopOn = false;
    if (i < 0) return;
    const MapPoint& p = liveOld[i];
    File f = SD.open(histList[p.file].path);
    if (!f) return;
    HistCols c = history_default_cols(LogKind::Wigle);
    {
        LineReader rd(f);
        char buf[160];
        for (int k = 0; k < 4 && rd.next(buf, sizeof(buf)); k++)
            if (strncmp(buf, "MAC,", 4) == 0) { history_cols_from_header(buf, &c); break; }
    }
    if (mapReadPopup(f, p.off, LogKind::Wigle, c)) {
        livePopOn = true;
        livePopX = p.x17;
        livePopY = p.y17;
    }
    f.close();
}

// Ponto tocado em (x, y): primeiro as redes ao vivo (da memoria), depois as antigas
// (do arquivo). Sem ponto: fecha o quadro.
void livePick(int16_t x, int16_t y, int16_t radius) {
    int i = liveNetPick(x, y, radius);
    if (i >= 0) {
        const LiveNet& r = liveNets[i];
        snprintf(mapPop[0], sizeof(mapPop[0]), "%s", r.ssid[0] ? r.ssid : "(oculta)");
        snprintf(mapPop[1], sizeof(mapPop[1]), "%d dBm  CH %u  AO VIVO", r.rssi, (unsigned)r.ch);
        snprintf(mapPop[2], sizeof(mapPop[2]), "%02X:%02X:%02X:%02X:%02X:%02X", r.mac[0], r.mac[1], r.mac[2],
                 r.mac[3], r.mac[4], r.mac[5]);
        livePopOn = true;
        livePopX = r.x17;
        livePopY = r.y17;
        return;
    }
    liveOldPopup(mapPick(liveOld, liveOldDrawn, x, y, radius));
}

void liveDrawFrame(bool cursor, bool fix, int32_t gx, int32_t gy) {
    mapDrawTiles();
    int16_t sx, sy, px = 0, py = 0;
    bool havePrev = false;
    for (int i = 0; i < liveTrail.n; i++) {  // trajeto do REC
        int32_t x, y;
        liveTrail.get(i, &x, &y);
        bool vis = map_to_screen(mapView, x, y, 320, 240, &sx, &sy);
        if (vis && havePrev) menuFb.drawLine(px, py, sx, sy, 0xF800);
        havePrev = vis;
        px = sx;
        py = sy;
    }
    mapDrawNets(liveOld, liveOldN);
    liveOldDrawn = liveOldN;
    for (int i = 0; i < liveNetsN; i++)  // ao vivo: contorno branco por cima das antigas
        if (map_to_screen(mapView, liveNets[i].x17, liveNets[i].y17, 320, 240, &sx, &sy)) {
            menuFb.fillRect(sx - 2, sy - 2, 5, 5, rssi_color(liveNets[i].rssi));
            menuFb.drawRect(sx - 2, sy - 2, 5, 5, TFT_WHITE);
        }
    if (fix && map_to_screen(mapView, gx, gy, 320, 240, &sx, &sy)) {  // posicao
        if (gps.speed.isValid() && gps.speed.kmph() > LIVE_ARROW_KMH) {
            int16_t xs[3], ys[3];
            map_arrow(sx, sy, gps.course.deg(), 10, xs, ys);
            menuFb.fillTriangle(xs[0], ys[0], xs[1], ys[1], xs[2], ys[2], TFT_YELLOW);
            menuFb.drawTriangle(xs[0], ys[0], xs[1], ys[1], xs[2], ys[2], TFT_BLACK);
        } else {
            menuFb.fillCircle(sx, sy, 4, TFT_YELLOW);
            menuFb.drawCircle(sx, sy, 5, TFT_BLACK);
        }
    }
    if (livePopOn && map_to_screen(mapView, livePopX, livePopY, 320, 240, &sx, &sy)) mapDrawPopupAt(sx, sy);
    if (cursor) mapDrawCross();
    char line[64];
    snprintf(line, sizeof(line), "AO VIVO Z%u %d+%d REDES%s%s", (unsigned)mapView.z, liveOldN, liveNetsN,
             fix ? "" : " SEM FIX", liveOldPartial || liveNetsFull ? " PARCIAL" : "");
    mapDrawTop(line);
    if (geoErr) snprintf(line, sizeof(line), "REC: %s", geoErr);
    else if (wigErr) snprintf(line, sizeof(line), "%s", wigErr);
    else if (liveLoading) snprintf(line, sizeof(line), "LENDO %d/%d", liveLoadK, liveLoadTotal);
    else if (gps.location.isValid()) snprintf(line, sizeof(line), "%.5f %.5f", gps.location.lat(), gps.location.lng());
    else snprintf(line, sizeof(line), "--");
    mapDrawFoot(line, true);
    mapButton(MAP_ZIN_X, "+", mapView.z < MAP_ZMAX ? 0x07E0 : 0x0200);
    mapButton(MAP_ZOUT_X, "-", mapView.z > MAP_ZMIN ? 0x07E0 : 0x0200);
    if (geoRec) mapButton(LIVE_REC_X, "PARAR", TFT_RED);
    else mapButton(LIVE_REC_X, "REC", 0x07E0);
    mapButton(LIVE_CTR_X, "CENTRO", liveFollow ? 0x0200 : TFT_CYAN);
    mapButton(GEO_EXIT_X, "sair", 0x07E0);
    menuFb.pushSprite(0, 0);
}

// Geo > MAPA. Abre no zoom 16 seguindo o GPS. Arrastar solta o "seguir"; CENTRO volta.
// Entrada como na analise (mapInput). Sai sempre por liveExit().
void runLiveMap() {
    if (menuFbReady) {
        liveOld = (MapPoint*)ps_malloc(LIVE_MAX_OLD * sizeof(MapPoint));
        liveTrailBuf = (int32_t*)ps_malloc(2 * LIVE_TRAIL_MAX * sizeof(int32_t));
        mapSx = (int16_t*)ps_malloc(2 * LIVE_MAX_OLD * sizeof(int16_t));
        mapSy = mapSx ? mapSx + LIVE_MAX_OLD : nullptr;
        liveNets = (LiveNet*)ps_malloc(LIVE_MAX_NETS * sizeof(LiveNet));
    }
    tft.fillScreen(TFT_BLACK);
    tft.setTextSize(1);
    tft.setTextDatum(MC_DATUM);
    if (!liveOld || !liveTrailBuf || !mapSx || !liveNets) {
        liveExit();
        tft.setTextColor(TFT_RED);
        tft.drawString("SEM MEMORIA PARA O MAPA", 160, 120);
        waitExitTap();
        return;
    }
    tft.setTextColor(0x07E0);
    tft.drawString("PROCURANDO VARREDURAS NO SD...", 160, 120);
    scanHistory();
    liveTrail.xy = liveTrailBuf;
    liveTrail.cap = LIVE_TRAIL_MAX;
    liveOldLoaded = false;
    liveFollow = true;
    livePopOn = false;
    mapView.z = 16;
    if (gps.location.isValid()) map_px17(gps.location.lng(), gps.location.lat(), &mapView.cx17, &mapView.cy17);
    else map_px17(-46.6333, -23.5505, &mapView.cx17, &mapView.cy17);  // centro de SP

    liveNetsN = 0;
    liveNetsFull = false;
    wigErr = nullptr;
    WiFi.mode(WIFI_STA);  // so escuta/varre: nao conecta a nada
    WiFi.disconnect();
    liveScanAt = millis() - LIVE_SCAN_MS;  // 1a varredura ja

    MapIn in;
    focusSet(LIVE_TARGETS, 5, 4, false);
    mapInputStart();
    bool dirty = true, lastFix = false;
    uint32_t lastDraw = 0, lastSec = 0;
    const char* lastGeoErr = geoErr;
    const char* lastWigErr = wigErr;
    int32_t gx = 0, gy = 0, lastSx = INT32_MIN, lastSy = INT32_MIN;
    while (true) {
        gpsPoll();
        geoRecTick();
        bool fix = gpsCurrentState() == GpsState::Fix;
        if (fix != lastFix) { lastFix = fix; dirty = true; }
        if (fix) {
            map_px17(gps.location.lng(), gps.location.lat(), &gx, &gy);
            int32_t rl = map_radius_px17(gps.location.lat(), LIVE_RELOAD_M);
            if (!liveLoading && (!liveOldLoaded || abs(gx - liveSq.cx) > rl || abs(gy - liveSq.cy) > rl)) {
                liveLoadStart(gx, gy, gps.location.lat());
                dirty = true;
            }
            if (millis() - lastSec >= 1000) {
                lastSec = millis();
                if (wigErr) dirty = true;
                if (geoRec) liveTrail.push(gx, gy);
                if (liveFollow) { mapView.cx17 = gx; mapView.cy17 = gy; }
                int s = 17 - mapView.z;
                if ((gx >> s) != lastSx || (gy >> s) != lastSy) { lastSx = gx >> s; lastSy = gy >> s; dirty = true; }
            }
        }

        if (liveWifiTick(fix, gx, gy)) dirty = true;
        if (!in.drag.dragging && liveLoadTick()) dirty = true;
        if (geoErr != lastGeoErr || wigErr != lastWigErr) {  // aviso do SD aparece mesmo parado
            lastGeoErr = geoErr;
            lastWigErr = wigErr;
            dirty = true;
        }

        uint16_t x, y;
        MapEv ev = mapInput(in, &x, &y);
        if (ev == MapEv::Quit) break;
        if (ev == MapEv::Tap) {
            if (geoExitHit(x, y)) break;
            if (geoRectHit(x, y, MAP_ZIN_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) map_zoom(mapView, +1);
            else if (geoRectHit(x, y, MAP_ZOUT_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) map_zoom(mapView, -1);
            else if (geoRectHit(x, y, LIVE_REC_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                if (geoRec) geoRecStop();
                else {
                    geoRecStart();
                    wigErr = nullptr;  // REC de novo: o log de Wi-Fi tenta de novo apos um erro
                }
            } else if (geoRectHit(x, y, LIVE_CTR_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                liveFollow = true;
                if (fix) { mapView.cx17 = gx; mapView.cy17 = gy; }
            } else if (y >= MAP_TOP_H && y < MAP_FOOT_Y) {
                livePick(x, y, MAP_TAP_RADIUS);
            }
        } else if (ev == MapEv::Center) {
            livePick(160, 120, 20);
        } else if (ev == MapEv::Pan) {
            liveFollow = false;
            livePopOn = false;
        }
        if (ev != MapEv::None) dirty = true;
        if (dirty && (!in.drag.dragging || millis() - lastDraw >= 80)) {
            liveDrawFrame(joyUsed && !in.buttons, fix, gx, gy);
            if (in.buttons) focusDrawCursor(TFT_YELLOW);
            lastDraw = millis();
            dirty = false;
        }
        delay(10);
    }
    liveExit();
}

void runHistoryApp() {
    screenPortrait(false);
    tft.fillScreen(TFT_BLACK);
    tft.setTextDatum(MC_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(0x07E0);
    tft.drawString("PROCURANDO VARREDURAS NO SD...", 160, 120);
    scanHistory();
    drawHistoryList();
    tapLatch = TapLatch();
    while (currentState == STATE_HISTORY) {
        gpsPoll();
        uint16_t x, y;
        if (takeTap(&x, &y)) {
            if (geoExitHit(x, y)) {
                currentState = STATE_GEO_RUVIEW;
                break;
            }
            if (geoRectHit(x, y, HIST_UP_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                if (histTop > 0) {
                    histTop = histTop >= HIST_ROWS ? histTop - HIST_ROWS : 0;
                    drawHistoryList();
                }
            } else if (geoRectHit(x, y, HIST_DOWN_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                if (histTop + HIST_ROWS < histCount) {
                    histTop += HIST_ROWS;
                    drawHistoryList();
                }
            } else if (y >= HIST_LIST_Y && y < HIST_LIST_Y + HIST_ROWS * HIST_ROW_H) {
                int idx = histTop + (y - HIST_LIST_Y) / HIST_ROW_H;
                if (idx < histCount) {
                    if (runMapView(histList[idx])) {
                        int top = histTop;
                        tft.fillScreen(TFT_BLACK);
                        scanHistory();
                        while (top > 0 && top >= histCount) top -= HIST_ROWS;
                        histTop = top > 0 ? top : 0;
                    }
                    drawHistoryList();
                    tapLatch = TapLatch();
                }
            }
        }
        idle(30);
    }
}

// ---------- RuView: redes mais fortes do final de um arquivo WiGLE ----------
// Usa a lista do historico (raiz do SD + subpastas de 1o nivel), entao enxerga as pastas
// em que o Marauder e o Bruce gravam, sem mudar esses firmwares.

RvTable rvTable;  // RV_MAX redes, ~0,5 KB estaticos
const int16_t RV_SWAP_X = 4;
const int16_t RV_ROW_Y = 36;
const int16_t RV_ROW_H = 22;

int rvWigleCount() {
    int n = 0;
    for (int i = 0; i < histCount; i++)
        if (histList[i].kind == LogKind::Wigle) n++;
    return n;
}

// Proximo arquivo WiGLE depois de 'from' (circular); -1 se nao ha nenhum.
int rvNextWigle(int from) {
    for (int k = 1; k <= histCount; k++) {
        int i = (from + k + histCount) % histCount;
        if (histList[i].kind == LogKind::Wigle) return i;
    }
    return -1;
}

// 0 = ok, 1 = erro ao abrir, 2 = arquivo sem coluna RSSI.
// Le so o cabecalho (3 primeiras linhas) e os ultimos RV_TAIL_BYTES, linha a linha.
int rvLoad(const HistEntry& e) {
    rvTable = RvTable();
    File f = SD.open(e.path);
    if (!f) return 1;
    HistCols cols = history_default_cols(LogKind::Wigle);
    char buf[256];
    {
        LineReader r(f);
        for (int i = 0; i < 3 && r.next(buf, sizeof(buf)); i++) {
            if (strncmp(buf, "MAC,", 4) == 0) {
                history_cols_from_header(buf, &cols);
                break;
            }
        }
    }
    uint32_t start = rv_tail_start(f.size());
    f.seek(start);
    LineReader r(f);
    if (start > 0) r.next(buf, sizeof(buf));  // descarta a linha cortada pelo seek
    uint32_t n = 0;
    while (r.next(buf, sizeof(buf))) {
        if ((++n & 0x3F) == 0) gpsPoll();
        RvNet net;
        if (rv_parse(cols, buf, &net)) rv_add(rvTable, net);
    }
    f.close();
    rv_sort(rvTable);
    return cols.rssi < 0 ? 2 : 0;
}

void rvDraw(const HistEntry* e, int status) {
    tft.fillScreen(TFT_BLACK);
    tft.setTextSize(1);
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(0x07E0);
    tft.drawString("RUVIEW // REDES PROXIMAS", 8, 4);
    drawRecBadge(4);
    tft.drawFastHLine(0, 16, 320, 0x07E0);

    char line[64];
    if (!hwStatus.sdCard) {
        tft.setTextColor(TFT_RED);
        tft.drawString("SEM CARTAO SD", 8, 30);
    } else if (!e) {
        tft.setTextColor(0x03E0);
        tft.drawString("NENHUM ARQUIVO WIGLE NO SD.", 8, 30);
        tft.drawString("FACA UMA VARREDURA NO MARAUDER OU BRUCE.", 8, 46);
    } else {
        tft.setTextColor(0x03E0);
        snprintf(line, sizeof(line), "%.50s", e->path);
        tft.drawString(line, 8, 20);
        if (status != 0 || rvTable.count == 0) {
            tft.setTextColor(status == 1 ? TFT_RED : TFT_YELLOW);
            tft.drawString(status == 1   ? "ERRO AO ABRIR O ARQUIVO"
                           : status == 2 ? "SEM COLUNA RSSI NESTE ARQUIVO"
                                         : "NENHUMA REDE COM RSSI NO FINAL DO ARQUIVO",
                           8, 44);
        }
        for (int i = 0; i < rvTable.count; i++) {
            const RvNet& n = rvTable.net[i];
            int16_t y = RV_ROW_Y + i * RV_ROW_H;
            uint16_t c = rssi_color(n.rssi);
            tft.fillCircle(10, y + 8, 3, c);
            tft.setTextDatum(TL_DATUM);
            tft.setTextColor(c);
            snprintf(line, sizeof(line), "%.18s", n.ssid[0] ? n.ssid : "(oculta)");
            tft.drawString(line, 20, y + 1);
            tft.setTextColor(0x03E0);
            tft.drawString(n.mac, 20, y + 11);
            tft.setTextColor(c);
            snprintf(line, sizeof(line), "%d", n.rssi);
            tft.drawString(line, 140, y + 5);
            rv_distance_text(line, sizeof(line), n.rssi);
            tft.drawString(line, 176, y + 5);
            int16_t bar = rv_bar_len(n.rssi, 76);
            tft.drawRect(236, y + 4, 78, 10, 0x0200);
            if (bar > 0) tft.fillRect(237, y + 5, bar, 8, c);
        }
    }
    if (rvWigleCount() > 1) drawButton(RV_SWAP_X, "TROCA", TFT_CYAN);
    drawExitButton(GEO_EXIT_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, "sair");

    static FocusRect rvTargets[2];
    int n = 0;
    if (rvWigleCount() > 1) rvTargets[n++] = {RV_SWAP_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H};
    rvTargets[n++] = EXIT_TARGET[0];
    focusSet(rvTargets, n, n - 1, false);
}

// O arquivo WiGLE com a rede vista por ultimo (data na ultima linha boa do final). Sem data em
// nenhum: o primeiro da lista. -1 = nao ha arquivo WiGLE.
int rvNewest() {
    int best = rvNextWigle(-1);
    char bestDate[20] = "";
    char buf[256];
    for (int i = 0; i < histCount; i++) {
        if (histList[i].kind != LogKind::Wigle) continue;
        gpsPoll();
        File f = SD.open(histList[i].path);
        if (!f) continue;
        HistCols cols = history_default_cols(LogKind::Wigle);
        {
            LineReader r(f);
            for (int k = 0; k < 3 && r.next(buf, sizeof(buf)); k++)
                if (strncmp(buf, "MAC,", 4) == 0) { history_cols_from_header(buf, &cols); break; }
        }
        uint32_t size = f.size(), start = size > 512 ? size - 512 : 0;
        f.seek(start);
        LineReader r(f);
        if (start > 0) r.next(buf, sizeof(buf));  // linha cortada
        char last[20] = "", d[20];
        while (r.next(buf, sizeof(buf)))
            if (wigle_date(cols, buf, d)) strcpy(last, d);
        f.close();
        if (strcmp(last, bestDate) > 0) { strcpy(bestDate, last); best = i; }
    }
    return best;
}

void runRuViewApp() {
    screenPortrait(false);
    tft.fillScreen(TFT_BLACK);
    tft.setTextDatum(MC_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(0x07E0);
    tft.drawString("PROCURANDO ARQUIVOS WIGLE NO SD...", 160, 120);
    scanHistory();
    int idx = rvNewest();
    int status = idx >= 0 ? rvLoad(histList[idx]) : 0;
    rvDraw(idx >= 0 ? &histList[idx] : nullptr, status);
    tapLatch = TapLatch();
    while (currentState == STATE_RUVIEW) {
        gpsPoll();
        uint16_t x, y;
        if (takeTap(&x, &y)) {
            if (geoExitHit(x, y)) {
                currentState = STATE_GEO_RUVIEW;
                break;
            }
            if (rvWigleCount() > 1 &&
                geoRectHit(x, y, RV_SWAP_X, GEO_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                idx = rvNextWigle(idx);
                status = rvLoad(histList[idx]);
                rvDraw(&histList[idx], status);
                tapLatch = TapLatch();
            }
        }
        idle(30);
    }
}
