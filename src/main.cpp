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

TFT_eSPI tft = TFT_eSPI();

// Estados da Interface
enum UIState {
    STATE_LOCK_SCREEN,
    STATE_BOOT_DIAG,
    STATE_LAUNCHER_MENU,
    STATE_GEO_RUVIEW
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
    if (y < 70) return;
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
    while (!takeTap(&tx, &ty)) idle(20, false);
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
        // Falha (ex.: particao vazia, imagem invalida) -> mostra o erro em vez de reiniciar.
        if (esp_ota_set_boot_partition(partition) == ESP_OK) esp_restart();
        tft.fillScreen(TFT_BLACK);
    }
    {
        tft.setTextColor(TFT_RED);
        tft.drawString("PARTITION EMPTY!", 160, 105);
        tft.setTextSize(1);
        tft.drawString("Grave o binario .bin na particao via esptool", 160, 130);
        idle(1800, false);
        tapLatch = TapLatch();
    }
}

// Faixa de texto do GPS na tela Geo (redesenhada ~1x/s).
void drawGpsInfo() {
    char line[64];
    tft.fillRect(0, 18, 320, 26, TFT_BLACK);
    // repoe a grade e o topo do radar apagados pela faixa
    for (int gx = 0; gx < 320; gx += 32) tft.drawFastVLine(gx, 18, 26, 0x0200);
    tft.drawFastHLine(0, 32, 320, 0x0200);
    tft.drawCircle(160, 120, 90, 0x03E0);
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

void runGeoRuViewApp() {
    tft.fillScreen(TFT_BLACK);
    // Grade tática de radar/mapa
    for (int x = 0; x < 320; x += 32) tft.drawFastVLine(x, 0, 240, 0x0200);
    for (int y = 0; y < 240; y += 32) tft.drawFastHLine(0, y, 320, 0x0200);

    tft.drawCircle(160, 120, 45, 0x07E0);
    tft.drawCircle(160, 120, 90, 0x03E0);
    tft.fillCircle(160, 120, 3, TFT_RED);

    tft.setTextDatum(TL_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(0x07E0);
    tft.drawString("GEO EXPLOIT // RUVIEW RADAR", 8, 8);

    // Botao "sair" no canto inferior direito (aqui so volta ao menu, sem reiniciar)
    launcher_exit_draw(drawExitButton);

    uint32_t lastGpsDraw = 0;
    bool firstDraw = true;
    while (currentState == STATE_GEO_RUVIEW) {
        gpsPoll();
        if (firstDraw || millis() - lastGpsDraw >= 1000) {
            firstDraw = false;
            lastGpsDraw = millis();
            drawGpsInfo();
        }
        uint16_t x, y;
        if (takeTap(&x, &y)) {
            if (exit_hit(x, y)) {
                currentState = STATE_LAUNCHER_MENU;
                break;
            }
        }
        idle(30);
    }
}
