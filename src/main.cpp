#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <SD.h>
#include <TFT_eSPI.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include "pinout_config.h"
#include "icons_placeholder.h"
#include "ft6336.h"
#include "launcher_exit.h"
#include <TinyGPSPlus.h>
#include "gps_logic.h"
#include "rf_check.h"
#include "geo_log.h"
#include "history_logic.h"
#include "rssi_logic.h"
#include "ruview_logic.h"

TFT_eSPI tft = TFT_eSPI();

// Estados da Interface
enum UIState {
    STATE_LOCK_SCREEN,
    STATE_BOOT_DIAG,
    STATE_LAUNCHER_MENU,
    STATE_GEO_RUVIEW,
    STATE_HISTORY,
    STATE_RUVIEW
};

UIState currentState = STATE_LOCK_SCREEN;
const String MASTER_PIN = "1337";
String enteredPin = "";

// Chuva Matrix
#define COLS 40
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

// GPS NEO-M8N (UART1)
TinyGPSPlus gps;
uint32_t gpsLastSentenceMs = 0;
void gpsPoll();

// Toque guardado durante esperas (para nao perder toques rapidos).
TapLatch tapLatch;
void idle(uint32_t ms, bool keepTaps = true);
bool takeTap(uint16_t* x, uint16_t* y);

// Protótipos
void initMatrix();
void updateMatrix();
void drawLockScreen();
void handleLockTouch(uint16_t x, uint16_t y);
void runHardwareDiagnostics();
void drawLauncherMenu();
void handleLauncherTouch(uint16_t x, uint16_t y);
void showFirmwareInfoModal(int fwIndex);
void launchPartition(const char* label);
void runGeoRuViewApp();
void runHistoryApp();
void runRuViewApp();
void drawExitButton(int16_t x, int16_t y, int16_t w, int16_t h, const char* label);
void drawGpsInfo();
GpsState gpsCurrentState();

void setup() {
    Serial.begin(115200);

    // Garantir que todos os dispositivos SPI iniciem desabilitados (HIGH)
    pinMode(PIN_TFT_CS, OUTPUT);   digitalWrite(PIN_TFT_CS, HIGH);
    pinMode(PIN_SD_CS, OUTPUT);    digitalWrite(PIN_SD_CS, HIGH);
    pinMode(PIN_CC1101_CS, OUTPUT);digitalWrite(PIN_CC1101_CS, HIGH);
    pinMode(PIN_NRF24_CS, OUTPUT); digitalWrite(PIN_NRF24_CS, HIGH);

    pinMode(PIN_TFT_BL, OUTPUT);
    digitalWrite(PIN_TFT_BL, HIGH);

    SPI.begin(PIN_SPI_SCLK, PIN_SPI_MISO, PIN_SPI_MOSI);
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    hwStatus.touch = ft6336_begin(Wire, PIN_TOUCH_RST);

    // GPS sempre ativo, inclusive quando o boot pula o diagnostico
    Serial1.setRxBufferSize(1024);
    Serial1.begin(9600, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);

    tft.init();
    tft.setRotation(1); // Paisagem 320x240
    tft.fillScreen(TFT_BLACK);

    initMatrix();
    // Volta de um firmware pelo "sair" (reinicio por software): direto ao menu.
    if (boot_entry_for(esp_reset_reason() == ESP_RST_SW) == BootEntry::LauncherMenu) {
        currentState = STATE_LAUNCHER_MENU;
        drawLauncherMenu();
    } else {
        drawLockScreen();
    }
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
        uint16_t tx, ty;
        if (ft6336_tap(&tx, &ty) && keepTaps) latch_put(tapLatch, tx, ty);
        delay(5);
    } while (millis() - start < ms);
}

// Toque guardado primeiro; senao, le o touch agora.
bool takeTap(uint16_t* x, uint16_t* y) {
    if (latch_take(tapLatch, x, y)) return true;
    return ft6336_tap(x, y);
}

GpsState gpsCurrentState() {
    return gps_state(gps.passedChecksum(), millis() - gpsLastSentenceMs,
                     gps.location.isValid(), gps.location.age());
}

void loop() {
    gpsPoll();
    uint16_t x = 0, y = 0;
    bool touched = takeTap(&x, &y);

    if (currentState == STATE_LOCK_SCREEN) {
        updateMatrix();
        drawLockScreen();
        if (touched) {
            handleLockTouch(x, y);
            idle(180);
        }
        idle(45);
    }
    else if (currentState == STATE_LAUNCHER_MENU) {
        updateMatrix();
        drawLauncherMenu();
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
        dropY[i] = random(-240, 0);
        dropSpeed[i] = random(4, 11);
    }
}

void updateMatrix() {
    tft.fillScreen(TFT_BLACK);
    tft.setTextSize(1);
    for (int i = 0; i < COLS; i++) {
        int px = i * 8;
        // Rastro verde escuro
        tft.setTextColor(0x03E0, TFT_BLACK);
        char c1 = (char)random(33, 126);
        tft.drawChar(c1, px, dropY[i] - 16);

        // Cabeça verde neon brilhante
        tft.setTextColor(0x07E0, TFT_BLACK);
        char c2 = (char)random(33, 126);
        tft.drawChar(c2, px, dropY[i]);

        dropY[i] += dropSpeed[i];
        if (dropY[i] > 250) {
            dropY[i] = random(-60, 0);
            dropSpeed[i] = random(4, 11);
        }
    }
}

void drawLockScreen() {
    if (!hwStatus.touch) {
        // Sem touch nao ha como digitar a senha: avisa em vez de parecer travado.
        tft.setTextDatum(BC_DATUM);
        tft.setTextSize(1);
        tft.setTextColor(TFT_RED, TFT_BLACK);
        tft.drawString("TOUCH FT6336 NAO RESPONDE - VERIFIQUE CTP_SDA/SCL/RST", 160, 238);
    }
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(0x07E0);
    tft.setTextSize(2);
    tft.drawString("ACCESS CONTROL", 160, 22);

    // Caixa do PIN
    tft.drawRect(85, 40, 150, 26, 0x07E0);
    String masked = "";
    for (unsigned int i = 0; i < enteredPin.length(); i++) masked += "* ";
    if (masked == "") masked = "_ _ _ _";
    tft.drawString(masked, 160, 53);

    // Teclado Numérico Sem Bordas (Grid 3x4)
    const char* keys[12] = {"1","2","3","4","5","6","7","8","9","CLR","0","OK"};
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 3; col++) {
            int idx = row * 3 + col;
            int kx = 75 + col * 85;
            int ky = 88 + row * 38;
            tft.setTextSize(2);
            if (idx == 9) tft.setTextColor(TFT_RED);
            else if (idx == 11) tft.setTextColor(TFT_CYAN);
            else tft.setTextColor(0x07E0);
            tft.drawString(keys[idx], kx, ky);
        }
    }
}

void handleLockTouch(uint16_t x, uint16_t y) {
    if (y < 70 || x < 32) return;  // x - 32 negativo daria coluna 0 (divisao trunca para zero)
    int col = (x - 32) / 85;
    int row = (y - 70) / 38;
    if (col < 0 || col > 2 || row < 0 || row > 3) return;

    const char* keys[12] = {"1","2","3","4","5","6","7","8","9","CLR","0","OK"};
    String key = keys[row * 3 + col];

    if (key == "CLR") {
        enteredPin = "";
    } else if (key == "OK") {
        if (enteredPin == MASTER_PIN) {
            enteredPin = "";
            currentState = STATE_BOOT_DIAG;
            runHardwareDiagnostics();
        } else {
            tft.fillScreen(TFT_BLACK);
            tft.setTextColor(TFT_RED);
            tft.setTextDatum(MC_DATUM);
            tft.drawString("ACCESS DENIED", 160, 120);
            enteredPin = "";
            idle(900, false);
        }
    } else if (enteredPin.length() < 6) {
        enteredPin += key;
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
    SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
    digitalWrite(PIN_CC1101_CS, LOW);
    // O CC1101 baixa o MISO quando o oscilador esta pronto.
    uint32_t t0 = millis();
    while (digitalRead(PIN_SPI_MISO) == HIGH && millis() - t0 < 10) {}
    SPI.transfer(CC1101_READ_VERSION);
    uint8_t v = SPI.transfer(0x00);
    digitalWrite(PIN_CC1101_CS, HIGH);
    SPI.endTransaction();
    return v;
}

// Le o SETUP_AW do NRF24L01 (reset = 0x03).
uint8_t rfReadNrf24SetupAw() {
    pinMode(PIN_NRF24_CE, OUTPUT);
    digitalWrite(PIN_NRF24_CE, LOW);
    SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
    digitalWrite(PIN_NRF24_CS, LOW);
    SPI.transfer(NRF24_READ_SETUP_AW);
    uint8_t v = SPI.transfer(0xFF);
    digitalWrite(PIN_NRF24_CS, HIGH);
    SPI.endTransaction();
    return v;
}

void runHardwareDiagnostics() {
    tft.fillScreen(TFT_BLACK);
    typeLine("> EXEC POST_DIAGNOSTIC.SH...", 0x07E0, 14);
    idle(250, false);

    // 1. Teste MicroSD
    hwStatus.sdCard = SD.begin(PIN_SD_CS);
    typeLine(hwStatus.sdCard ? "[OK]   MICROSD 64GB FAT32" : "[FAIL] MICROSD NOT DETECTED",
             hwStatus.sdCard ? 0x07E0 : TFT_RED, 38);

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

    // 5. Teste UART GPS NEO-M8N: espera uma sentenca NMEA valida (checksum ok).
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

    // 6. Touch capacitivo FT6336 (detectado no setup)
    typeLine(hwStatus.touch ? "[OK]   TOUCH FT6336" : "[FAIL] TOUCH FT6336",
             hwStatus.touch ? 0x07E0 : TFT_RED, 148);

    idle(400, false);
    typeLine("> BOOTING MULTI-BOOT MATRIX UI...", TFT_CYAN, 176);
    idle(900, false);
    tapLatch = TapLatch();

    currentState = STATE_LAUNCHER_MENU;
}

void drawLauncherMenu() {
    // Barra Superior
    tft.fillRect(0, 0, 320, 18, TFT_BLACK);
    tft.drawFastHLine(0, 18, 320, 0x07E0);
    tft.setTextDatum(TL_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(0x07E0);
    tft.drawString("ESP32-S3 MULTI-BOOT", 8, 5);
    tft.drawRect(290, 4, 22, 10, 0x07E0);
    tft.fillRect(292, 6, 16, 6, 0x07E0);

    // Grid 2x2 sem bordas (flutuando sobre o Matrix)
    // Q1: BRUCE (Top-Left)
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_CYAN);
    tft.setTextSize(2);
    tft.drawString("BRUCE", 80, 65);
    tft.setTextSize(1);
    tft.setTextColor(0x07E0);
    tft.drawString("(i)", 80, 108);

    // Q2: GHOST ESP (Top-Right)
    tft.setTextColor(0x915F); // Roxo Neon
    tft.setTextSize(2);
    tft.drawString("GHOST ESP", 240, 65);
    tft.setTextSize(1);
    tft.setTextColor(0x07E0);
    tft.drawString("(i)", 240, 108);

    // Q3: MARAUDER (Bottom-Left)
    tft.setTextColor(TFT_RED);
    tft.setTextSize(2);
    tft.drawString("MARAUDER", 80, 175);
    tft.setTextSize(1);
    tft.setTextColor(0x07E0);
    tft.drawString("(i)", 80, 218);

    // Q4: HACKER MAP / GEO EXPLOIT (Bottom-Right)
    tft.setTextColor(TFT_RED);
    tft.setTextSize(1);
    tft.drawString("HACKER MAP", 240, 168);
    tft.setTextColor(TFT_WHITE);
    tft.drawString("GEO EXPLOIT", 240, 182);
    tft.setTextColor(0x07E0);
    tft.drawString("(i)", 240, 218);

    // Nota: Para exibir seus bitmaps RGB565 convertidos pelo tools/convert_icons.py:
    // tft.pushImage(32, 24, ICON_WIDTH, ICON_HEIGHT, bruce_icon, CHROMA_KEY_COLOR);
}

void handleLauncherTouch(uint16_t x, uint16_t y) {
    if (y < 20) return;

    int col = (x < 160) ? 0 : 1;
    int row = (y < 130) ? 0 : 1;
    int fwIndex = row * 2 + col;

    // Verifica se tocou na área do botão (i) na parte inferior de cada quadrante
    bool isInfoTap = (row == 0 && y > 95) || (row == 1 && y > 205);

    if (isInfoTap) {
        showFirmwareInfoModal(fwIndex);
        return;
    }

    // Inicia o Firmware selecionado
    if (fwIndex == 0) launchPartition("app1"); // Bruce
    else if (fwIndex == 1) launchPartition("app2"); // GhostESP
    else if (fwIndex == 2) launchPartition("app3"); // Marauder
    else if (fwIndex == 3) {
        currentState = STATE_GEO_RUVIEW;
    }
}

void showFirmwareInfoModal(int fwIndex) {
    tft.fillRect(20, 35, 280, 170, TFT_BLACK);
    tft.drawRect(20, 35, 280, 170, 0x07E0);
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(0x07E0);
    tft.setTextSize(2);

    if (fwIndex == 0) {
        tft.drawString("BRUCE FIRMWARE", 32, 48);
        tft.setTextSize(1);
        tft.drawString("Multi-tool RF (CC1101), NFC (PN532),", 32, 80);
        tft.drawString("IR Blaster, BadUSB e analise Wi-Fi/BLE.", 32, 95);
    } else if (fwIndex == 1) {
        tft.drawString("GHOST ESP", 32, 48);
        tft.setTextSize(1);
        tft.drawString("Auditoria wireless rapida, beacon spam,", 32, 80);
        tft.drawString("deauth, captura handshake e BLE.", 32, 95);
    } else if (fwIndex == 2) {
        tft.drawString("ESP32 MARAUDER", 32, 48);
        tft.setTextSize(1);
        tft.drawString("Suite ofensiva Wi-Fi/Bluetooth, Sniffer", 32, 80);
        tft.drawString("PCAP no MicroSD, Wardriving com GPS.", 32, 95);
    } else {
        tft.drawString("GEO EXPLOIT / RUVIEW", 32, 48);
        tft.setTextSize(1);
        tft.drawString("Mapa Offline SD + GPS NEO-M8N +", 32, 80);
        tft.drawString("Scanner Bluetooth Find Hub / Tags.", 32, 95);
    }

    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_CYAN);
    tft.drawString("[ TOQUE PARA FECHAR ]", 160, 185);
    idle(300, false);
    tapLatch = TapLatch();
    uint16_t tx, ty;
    // keepTaps=true: o idle guarda o toque no latch e o takeTap o entrega.
    while (!takeTap(&tx, &ty)) idle(20);
}

void launchPartition(const char* label) {
    const esp_partition_t* partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, label);

    tft.fillScreen(TFT_BLACK);
    tft.setTextDatum(MC_DATUM);

    if (partition != NULL) {
        tft.setTextColor(0x07E0);
        tft.drawString("SWITCHING BOOT PARTITION...", 160, 110);
        tft.drawString(label, 160, 130);
        idle(700, false);
        // Falha (ex.: imagem invalida) -> mostra o erro em vez de reiniciar.
        esp_err_t err = esp_ota_set_boot_partition(partition);
        if (err == ESP_OK) esp_restart();
        tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_RED);
        tft.setTextSize(1);
        tft.drawString("IMAGEM INVALIDA NA PARTICAO", 160, 105);
        tft.drawString(esp_err_to_name(err), 160, 125);
        tft.drawString("Regrave o .bin com tools/flash_firmwares.py", 160, 145);
    } else {
        tft.setTextColor(TFT_RED);
        tft.drawString("PARTITION EMPTY!", 160, 105);
        tft.setTextSize(1);
        tft.drawString("Grave o binario .bin na particao via esptool", 160, 130);
    }
    idle(1800, false);
    tapLatch = TapLatch();
}

// ---------- Tela Geo: radar, GPS ao vivo e gravacao do trajeto ----------

// Botoes da barra inferior (mesma altura/tamanho do "sair").
const int16_t REC_BTN_X = 4;
const int16_t HIST_BTN_X = 64;  // sem sobrepor a area de toque do REC
const int16_t RV_BTN_X = 124;   // RADAR (RuView)

// Gravacao do trajeto no SD
File geoFile;
bool geoRec = false;         // usuario ligou o REC
bool geoFileOpen = false;    // arquivo criado (so no primeiro ponto com fix)
uint32_t geoPoints = 0;
uint32_t geoLastLogMs = 0;
uint32_t geoLastFlushMs = 0;
char geoPath[40] = "";
const char* geoErr = nullptr; // mensagem de erro do SD, se houver

// SD inicializa no POST; quando o boot pula o POST (volta pelo "sair"), inicializa aqui.
bool ensureSd() {
    if (!hwStatus.sdCard) hwStatus.sdCard = SD.begin(PIN_SD_CS);
    return hwStatus.sdCard;
}

// Limpa uma faixa horizontal da tela Geo e redesenha grade e radar nela.
void clearGeoBand(int16_t y, int16_t h) {
    tft.fillRect(0, y, 320, h, TFT_BLACK);
    for (int gx = 0; gx < 320; gx += 32) tft.drawFastVLine(gx, y, h, 0x0200);
    for (int gy = 0; gy < 240; gy += 32)
        if (gy >= y && gy < y + h) tft.drawFastHLine(0, gy, 320, 0x0200);
    tft.drawCircle(160, 120, 45, 0x07E0);
    tft.drawCircle(160, 120, 90, 0x03E0);
    tft.fillCircle(160, 120, 3, TFT_RED);
}

void drawButton(int16_t x, const char* label, uint16_t color) {
    tft.fillRect(x, EXIT_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, TFT_BLACK);
    tft.drawRect(x, EXIT_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, color);
    tft.setTextDatum(MC_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(color);
    tft.drawString(label, x + EXIT_BTN_W / 2, EXIT_BTN_Y + EXIT_BTN_H / 2);
}

void drawGeoButtons() {
    if (geoRec) drawButton(REC_BTN_X, "PARAR", TFT_RED);
    else drawButton(REC_BTN_X, "REC", 0x07E0);
    drawButton(HIST_BTN_X, "HIST", TFT_CYAN);
    drawButton(RV_BTN_X, "RADAR", TFT_YELLOW);
    // "sair" no canto inferior direito (aqui so volta ao menu, sem reiniciar)
    launcher_exit_draw(drawExitButton);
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
        geo_log_filename(geoPath, sizeof(geoPath), true, gps.date.year(), gps.date.month(),
                         gps.date.day(), gps.time.hour(), gps.time.minute(), gps.time.second(), 0);
        // Parar e iniciar o REC no mesmo segundo: nao anexar ao arquivo antigo (cabecalho duplicado).
        if (SD.exists(geoPath)) timeOk = false;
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

void geoRecStart() {
    geoErr = nullptr;
    if (!ensureSd()) {
        geoErr = "SEM CARTAO SD";
        return;
    }
    geoRec = true;
    geoFileOpen = false;
    geoLastLogMs = 0;
}

// Grava um ponto por segundo enquanto houver fix. Retorna true se gravou.
bool geoRecTick() {
    if (!geoRec || gpsCurrentState() != GpsState::Fix) return false;
    if (geoLastLogMs != 0 && millis() - geoLastLogMs < GEO_LOG_PERIOD_MS) return false;
    geoLastLogMs = millis();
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
    if (millis() - geoLastFlushMs >= GEO_LOG_FLUSH_MS) {
        geoFile.flush();
        geoLastFlushMs = millis();
    }
    return true;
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
    drawGeoScreen();
    uint32_t lastGpsDraw = millis();
    while (currentState == STATE_GEO_RUVIEW) {
        gpsPoll();
        if (geoRecTick()) {
            if (!geoRec) drawGeoButtons();  // parou por erro
            drawRecStatus();
        }
        if (millis() - lastGpsDraw >= 1000) {
            lastGpsDraw = millis();
            drawGpsInfo();
        }
        uint16_t x, y;
        if (takeTap(&x, &y)) {
            if (exit_hit(x, y)) {
                geoRecStop();
                currentState = STATE_LAUNCHER_MENU;
                break;
            }
            if (rect_hit(x, y, REC_BTN_X, EXIT_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                if (geoRec) geoRecStop();
                else geoRecStart();
                drawGeoButtons();
                drawRecStatus();
            } else if (rect_hit(x, y, HIST_BTN_X, EXIT_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                geoRecStop();
                currentState = STATE_HISTORY;
                break;
            } else if (rect_hit(x, y, RV_BTN_X, EXIT_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                geoRecStop();
                currentState = STATE_RUVIEW;
                break;
            }
        }
        idle(30);
    }
}

// ---------- Historico: varreduras antigas no SD ----------

const int HIST_MAX = 64;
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
HistEntry histList[HIST_MAX];
int histCount = 0;
int histTop = 0;
bool histTruncated = false;  // havia mais arquivos que HIST_MAX

// Leitor de linhas com buffer (muito mais rapido que ler byte a byte do SD).
// Linhas maiores que o buffer de saida sao cortadas e o resto e descartado.
struct LineReader {
    File& f;
    uint8_t buf[512];
    int pos = 0;
    int len = 0;
    explicit LineReader(File& file) : f(file) {}
    bool next(char* out, size_t n) {
        size_t used = 0;
        bool gotAny = false;
        while (true) {
            if (pos >= len) {
                len = f.read(buf, sizeof(buf));
                pos = 0;
                if (len <= 0) {
                    len = 0;
                    out[used] = '\0';
                    return gotAny;
                }
            }
            char c = (char)buf[pos++];
            gotAny = true;
            if (c == '\n') break;
            if (c != '\r' && used + 1 < n) out[used++] = c;
        }
        out[used] = '\0';
        return true;
    }
};

void histConsider(File& f) {
    const char* path = f.path();
    // Atalho: sem extensao .csv/.log nem abre (history_classify com cabecalho WiGLE so checa o nome).
    if (history_classify(path, "WigleWifi") == LogKind::None) return;
    char first[96];
    LineReader r(f);
    if (!r.next(first, sizeof(first))) first[0] = '\0';
    LogKind kind = history_classify(path, first);
    if (kind == LogKind::None) return;
    if (histCount >= HIST_MAX) { histTruncated = true; return; }
    if (strlen(path) >= sizeof(histList[0].path)) return;  // nao cabe: abrir um caminho cortado falharia
    HistEntry& e = histList[histCount++];
    strcpy(e.path, path);
    e.kind = kind;
    e.size = f.size();
}

// Raiz do SD e subpastas de 1o nivel.
void scanHistory() {
    histCount = 0;
    histTop = 0;
    histTruncated = false;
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
    // Ordenacao por insercao (no maximo 64 itens).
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
        snprintf(line, sizeof(line), "%s %s", geo ? "[GEO]" : "[WIG]", e.path + (plen > 42 ? plen - 42 : 0));
        tft.drawString(line, 8, y + 7);
        char sz[12];
        formatSize(sz, sizeof(sz), e.size);
        tft.setTextDatum(TR_DATUM);
        tft.drawString(sz, 312, y + 7);
        tft.drawFastHLine(8, y + HIST_ROW_H - 1, 304, 0x0200);
    }

    drawButton(HIST_UP_X, "ACIMA", histTop > 0 ? 0x07E0 : 0x0200);
    drawButton(HIST_DOWN_X, "ABAIXO", histTop + HIST_ROWS < histCount ? 0x07E0 : 0x0200);
    launcher_exit_draw(drawExitButton);
}

// Espera o toque em "sair" (o idle guarda o toque no latch; o takeTap o entrega).
void waitExitTap() {
    launcher_exit_draw(drawExitButton);
    tapLatch = TapLatch();
    uint16_t x, y;
    while (true) {
        if (takeTap(&x, &y) && exit_hit(x, y)) break;
        idle(30);
    }
}

// Limite de linhas lidas por passada no detalhe, para arquivos enormes nao travarem a tela.
const uint32_t HIST_DETAIL_MAX_LINES = 40000;

// A cada 64 linhas: le o GPS e deixa o "sair" cancelar a leitura. true = cancelar.
bool histScanTick(uint32_t n) {
    if ((n & 0x3F) != 0) return false;
    gpsPoll();
    uint16_t x, y;
    return ft6336_tap(&x, &y) && exit_hit(x, y);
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

void runHistoryApp() {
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
            if (exit_hit(x, y)) {
                currentState = STATE_GEO_RUVIEW;
                break;
            }
            if (rect_hit(x, y, HIST_UP_X, EXIT_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                if (histTop > 0) {
                    histTop = histTop >= HIST_ROWS ? histTop - HIST_ROWS : 0;
                    drawHistoryList();
                }
            } else if (rect_hit(x, y, HIST_DOWN_X, EXIT_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                if (histTop + HIST_ROWS < histCount) {
                    histTop += HIST_ROWS;
                    drawHistoryList();
                }
            } else if (y >= HIST_LIST_Y && y < HIST_LIST_Y + HIST_ROWS * HIST_ROW_H) {
                int idx = histTop + (y - HIST_LIST_Y) / HIST_ROW_H;
                if (idx < histCount) {
                    showHistoryDetail(histList[idx]);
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
    launcher_exit_draw(drawExitButton);
}

void runRuViewApp() {
    tft.fillScreen(TFT_BLACK);
    tft.setTextDatum(MC_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(0x07E0);
    tft.drawString("PROCURANDO ARQUIVOS WIGLE NO SD...", 160, 120);
    scanHistory();
    int idx = rvNextWigle(-1);
    int status = idx >= 0 ? rvLoad(histList[idx]) : 0;
    rvDraw(idx >= 0 ? &histList[idx] : nullptr, status);
    tapLatch = TapLatch();
    while (currentState == STATE_RUVIEW) {
        gpsPoll();
        uint16_t x, y;
        if (takeTap(&x, &y)) {
            if (exit_hit(x, y)) {
                currentState = STATE_GEO_RUVIEW;
                break;
            }
            if (rvWigleCount() > 1 &&
                rect_hit(x, y, RV_SWAP_X, EXIT_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, EXIT_HIT_PAD)) {
                idx = rvNextWigle(idx);
                status = rvLoad(histList[idx]);
                rvDraw(&histList[idx], status);
                tapLatch = TapLatch();
            }
        }
        idle(30);
    }
}
