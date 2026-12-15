/*
 * Cyber-Deck: ESP32-S3 N16R8 DevKitC-1 + ST7789 2.8" + touch resistivo XPT2046 (SPI)
 * Interface de placa do Bruce, baseada em boards/ES3C28P.
 *
 * Pinos iguais ao launcher do multi-boot (include/pinout_config.h):
 *   SPI compartilhado  SCK 12, MISO 13, MOSI 11
 *   Tela               CS 10, DC 9, RST 14, BL 21
 *   MicroSD            CS 5
 *   CC1101             CS 6, GDO0 16
 *   NRF24              CS 7, CE 15
 *   I2C                SDA 8, SCL 18 (PN532 0x24)
 *   Touch XPT2046      CS 2, no SPI da tela (IRQ sem ligacao)
 *   GPS                RX 17 (TX do modulo; o RX dele fica sem ligacao)
 *   IR                 TX 38, RX 39
 *
 * "sair": segurar o dedo ~1 s no canto inferior direito, ou segurar ~1 s o botao externo
 * (GPIO 4 para GND), volta ao launcher (ota_0).
 */

#include "core/bus_HAL.h"
#include "core/powerSave.h"
#include "core/utils.h"
#include "hal/bright/bright.h"
#include "hal/device.h"
#include "hal/inputs/touch.h"
#include "CYD28_TouchscreenR.h"
#include <Arduino.h>
#include <Wire.h>
#include <globals.h>
#include <interface.h>
#include <esp_heap_caps.h>
#include <nvs.h>

#include "joystick_logic.h"
#include "launcher_exit.h"

// Sem confirmar o app no boot, qualquer reinicio (RST, travamento) volta ao launcher.
extern "C" bool verifyRollbackLater() { return true; }

#define CD_SCK 12
#define CD_MISO 13
#define CD_MOSI 11
#define CD_SD_CS 5
#define CD_CC1101_CS 6
#define CD_CC1101_GDO0 16
#define CD_NRF24_CS 7
#define CD_NRF24_CE 15
#define CD_I2C_SDA 8
#define CD_I2C_SCL 18
#define CD_TOUCH_CS CYD28_TouchR_CS
#define CD_BTN_PIN 0 // BOOT da DevKit
// Joystick 5D (mesmos pinos do launcher, include/pinout_config.h). O RST do modulo e o
// GPIO 4 (EXIT_BUTTON_PIN): toque rapido = voltar, segurado ~1 s = launcher.
#define CD_JOY_UP 40
#define CD_JOY_DOWN 41
#define CD_JOY_LEFT 42
#define CD_JOY_RIGHT 47
#define CD_JOY_MID 48
#define CD_BTN_ACT LOW

static DeviceTouch touchCfg() {
    DeviceTouch cfg;
    // XPT2046: mesma tabela das CYD com XPT2046 (o Bruce calibra em rotacao 0 e gira aqui).
    // rotation:        0      1      2      3
    const bool swapXY[4] = {true, false, true, false};
    const bool mirrorX[4] = {true, false, false, true};
    const bool mirrorY[4] = {false, false, true, true};
    for (int i = 0; i < 4; i++) {
        cfg.SwapXY[i] = swapXY[i];
        cfg.MirrorX[i] = mirrorX[i];
        cfg.MirrorY[i] = mirrorY[i];
    }
    return cfg;
}

void _setup_gpio() {
    // Todos os CS do SPI compartilhado em HIGH antes de qualquer acesso.
    for (int cs : {TFT_CS, CD_TOUCH_CS, CD_SD_CS, CD_CC1101_CS, CD_NRF24_CS}) {
        pinMode(cs, OUTPUT);
        digitalWrite(cs, HIGH);
    }

    pinMode(EXIT_BUTTON_PIN, INPUT_PULLUP); // botao "sair" externo (GPIO 4 para GND)
    for (int p : {CD_JOY_UP, CD_JOY_DOWN, CD_JOY_LEFT, CD_JOY_RIGHT, CD_JOY_MID}) pinMode(p, INPUT_PULLUP);

    // malloc comum de 128 B para cima vai para a PSRAM (o padrao do core e 4 KB). Sem isso,
    // alocacoes pequenas do menu picavam o maior bloco DMA interno (69 KB -> 32 KB) e o
    // Bluetooth, que precisa de ~38 KB seguidos, recusava ligar ("Low RAM"). Quem precisa
    // de memoria interna (Wi-Fi, BLE, DMA, pilhas) ja pede com MALLOC_CAP_INTERNAL/DMA.
    heap_caps_malloc_extmem_enable(128);

    // O sys_i2c e o barramento dos perifericos da propria placa, que o bus_HAL supoe ja
    // iniciado pelo init dela (o M5.begin() dos M5Stack). Aqui ninguem chama Wire.begin(),
    // e declarar o 8/18 como sys fazia o userBusOpen() recusar ("sysConfigured") o unico
    // caminho que de fato chama wire->begin(): o PN532 nunca era encontrado. Esta placa nao
    // tem periferico de sistema no I2C, entao o sys fica sem pinos e o 8/18 e so o i2c_bus.
    bruceConfigPins.sys_i2c = {GPIO_NUM_NC, GPIO_NUM_NC};
    bruceConfigPins.i2c_bus = {(gpio_num_t)CD_I2C_SDA, (gpio_num_t)CD_I2C_SCL};
    bruceConfigPins.rfTx = CD_CC1101_GDO0;
    bruceConfigPins.rfRx = CD_CC1101_GDO0;
    bruceConfigPins.irTx = 38;
    bruceConfigPins.irRx = 39;
    bruceConfigPins.rotation = 0; // em pe (retrato 240x320), igual ao Marauder
    bruceConfigPins.uart_bus = {(gpio_num_t)44, (gpio_num_t)43}; // rx, tx
    bruceConfigPins.gps_bus = {(gpio_num_t)17, GPIO_NUM_NC}; // rx, tx
    bruceConfigPins.badusb_bus = {(gpio_num_t)44, (gpio_num_t)43};
    bruceConfigPins.outer_bus = {
        (gpio_num_t)CD_SCK, (gpio_num_t)CD_MISO, (gpio_num_t)CD_MOSI, GPIO_NUM_NC
    };
    bruceConfigPins.PN532_bus = {
        (gpio_num_t)CD_SCK, (gpio_num_t)CD_MISO, (gpio_num_t)CD_MOSI, GPIO_NUM_NC
    }; // so usado no modo SPI; aqui o PN532 esta em I2C
    bruceConfigPins.CC1101_bus = {
        (gpio_num_t)CD_SCK,
        (gpio_num_t)CD_MISO,
        (gpio_num_t)CD_MOSI,
        (gpio_num_t)CD_CC1101_CS,
        (gpio_num_t)CD_CC1101_GDO0,
        GPIO_NUM_NC
    }; // sck,miso,mosi,cs,gdo0,gdo2
    bruceConfigPins.NRF24_bus = {
        (gpio_num_t)CD_SCK,
        (gpio_num_t)CD_MISO,
        (gpio_num_t)CD_MOSI,
        (gpio_num_t)CD_NRF24_CS,
        (gpio_num_t)CD_NRF24_CE
    }; // sck,miso,mosi,cs(ss),ce
    bruceConfigPins.SDCARD_bus = {
        (gpio_num_t)CD_SCK, (gpio_num_t)CD_MISO, (gpio_num_t)CD_MOSI, (gpio_num_t)CD_SD_CS
    }; // sck,miso,mosi,cs (divide o SPI com a tela e os radios)
#if !defined(LITE_VERSION)
    bruceConfigPins.W5500_bus = {
        (gpio_num_t)CD_SCK, (gpio_num_t)CD_MISO, (gpio_num_t)CD_MOSI, GPIO_NUM_NC, GPIO_NUM_NC, GPIO_NUM_NC
    };
#endif

    setSysI2CBus(&Wire);

    bruceConfigPins.rfModule = CC1101_SPI_MODULE;
    bruceConfigPins.rfidModule = PN532_I2C_MODULE;

    Serial.begin(115200);
}

// Calibracao do launcher (include/xpt2046.h, XPT_CAL_*). No CYD28 o xraw e o canal 0x90 e o
// yraw o 0xD0: o inverso da TFT_eSPI, entao o XPT_CAL_SWAP_XY=1 do launcher vira "sem troca"
// aqui. r=0: sem troca e sem inversao (deitado, 320x240). Em pe (rotacao 0) o touchCfg()
// troca os eixos e espelha o X: x = 240 - y_deitado, y = x_deitado, que e a rotacao 0 do ST7789.
#define CD_TOUCH_X0 142
#define CD_TOUCH_X1 3805
#define CD_TOUCH_Y0 206
#define CD_TOUCH_Y1 3781
#define CD_TOUCH_ROT 0

// Grava a calibracao fixa no NVS "touch_cal" antes do loadTouchCalibration() do main.cpp:
// a calibracao automatica do Bruce (4 cantos em rotacao 0) saiu errada nesta tela.
// O NVS so grava de fato quando o valor muda.
static void cdStoreTouchCalibration() {
    nvs_handle_t h;
    if (nvs_open("touch_cal", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_u16(h, "x0", CD_TOUCH_X0);
    nvs_set_u16(h, "x1", CD_TOUCH_X1);
    nvs_set_u16(h, "y0", CD_TOUCH_Y0);
    nvs_set_u16(h, "y1", CD_TOUCH_Y1);
    nvs_set_u8(h, "r", CD_TOUCH_ROT);
    nvs_commit(h);
    nvs_close(h);
}

// O probe do CYD28 le o MISO uma vez; se falhar (MISO alto no SPI compartilhado), o toque
// fica desligado ate o proximo boot. O InputHandler tenta de novo a cada 1 s.
static bool cdTouchOk = false;

void _post_setup_gpio() {
    // Touch no SPI da tela (mesmo SPIClass): so depois do tft.init().
    cdTouchOk = hal_touch_init(touchCfg(), 0, true);
    // log_e: o nivel que sai na COM3 (o Serial do Bruce vai para o USB nativo).
    log_e("cyberdeck: touch XPT2046 %s", cdTouchOk ? "ok" : "nao respondeu, tentando de novo");
    cdStoreTouchCalibration();
    // De novo: o arquivo de pinos, ja lido aqui, pode ter guardado o GPS no 44 antigo.
    bruceConfigPins.gps_bus = {(gpio_num_t)17, GPIO_NUM_NC};
    // Pelo mesmo motivo, o I2C e o leitor de RFID. O arquivo pode ter guardado outros pinos
    // ou outro modulo (RC522, PN532 em SPI), e ai o PN532 do cyberdeck nao e encontrado,
    // mesmo o launcher achando ele no 0x24 com a mesma fiacao.
    bruceConfigPins.sys_i2c = {GPIO_NUM_NC, GPIO_NUM_NC};
    bruceConfigPins.i2c_bus = {(gpio_num_t)CD_I2C_SDA, (gpio_num_t)CD_I2C_SCL};
    bruceConfigPins.rfidModule = PN532_I2C_MODULE;
    hal_bright_attach(TFT_BL);
    hal_bright_set(TFT_BL, 100);
    // ST7789 desta tela: cores certas sem inversao (o bruceConf.json nao pode ligar a inversao).
    bruceConfig.colorInverted = 0;
    tft.invertDisplay(0);
}

void _setBrightness(uint8_t brightval) { hal_bright_set(TFT_BL, brightval); }

// Marcada pelo teclado do Bruce enquanto ele esta aberto (patch_bruce.py, mykeyboard.cpp).
bool cdKeyboardOpen = false;

// Joystick -> comandos do Bruce. So Prev/Next (sem Up/Down juntos: varias telas aceitam os
// dois e andariam duas vezes). Cima/baixo segurados repetem (joy_update).
// No teclado (modo de 5 botoes): esq/dir = Prev/Next na linha, cima/baixo = Up/Down.
static void cdJoystick() {
    static JoyState js;
    uint8_t m = 0;
    if (digitalRead(CD_JOY_UP) == LOW) m |= JOY_UP;
    if (digitalRead(CD_JOY_DOWN) == LOW) m |= JOY_DOWN;
    if (digitalRead(CD_JOY_LEFT) == LOW) m |= JOY_LEFT;
    if (digitalRead(CD_JOY_RIGHT) == LOW) m |= JOY_RIGHT;
    if (digitalRead(CD_JOY_MID) == LOW) m |= JOY_MID;
    if (digitalRead(EXIT_BUTTON_PIN) == LOW) m |= JOY_BACK;
    JoyEvent e = joy_update(js, m, millis());
    if (e == JoyEvent::None) return;
    if (wakeUpScreen()) return;  // o 1o toque so acende a tela
    AnyKeyPress = true;
    switch (e) {
        case JoyEvent::Up:
            if (cdKeyboardOpen) UpPress = true;
            else PrevPress = true;
            break;
        case JoyEvent::Left: PrevPress = true; break;
        case JoyEvent::Down:
            if (cdKeyboardOpen) DownPress = true;
            else NextPress = true;
            break;
        case JoyEvent::Right: NextPress = true; break;
        case JoyEvent::Select: SelPress = true; break;
        case JoyEvent::Back: EscPress = true; break;
        default: break;
    }
}

void InputHandler(void) {
    static long tm = 0;
    static uint32_t touchRetry = 0;

    cdJoystick();

    if (!cdTouchOk && millis() - touchRetry > 1000) {
        touchRetry = millis();
        cdTouchOk = hal_touch_init(touchCfg(), 0, true);
        log_e("cyberdeck: touch XPT2046 %s", cdTouchOk ? "voltou" : "ainda sem resposta");
    }

    if (millis() - tm > 200 || LongPress) {
        // "sair" por botao fisico: independe do touch.
        launcher_exit_button_hold(digitalRead(EXIT_BUTTON_PIN) == LOW, millis());
        BruceTouchPoint t{};
        bool down = hal_touch_read(touchCfg(), t);
        // "sair": dedo parado ~1 s no canto inferior direito -> reinicia no launcher.
        launcher_exit_hold_wh(down, (uint16_t)t.x, (uint16_t)t.y, millis(), tft.width(), tft.height());
        if (down) {
            tm = millis();
            if (!hal_touch_apply(t)) return;
        }

        if (digitalRead(CD_BTN_PIN) == CD_BTN_ACT) {
            if (!wakeUpScreen()) {
                AnyKeyPress = true;
                SelPress = true;
            }
            while (digitalRead(CD_BTN_PIN) == CD_BTN_ACT) delay(10);
        }
    }
}

// Alimentacao por power bank: nao ha bateria nem desligamento por software.
void powerOff() {
    hal_bright_set(TFT_BL, 0);
    esp_sleep_enable_ext0_wakeup((gpio_num_t)CD_BTN_PIN, CD_BTN_ACT);
    esp_deep_sleep_start();
}

void goToDeepSleep() { powerOff(); }

void checkReboot() {}
