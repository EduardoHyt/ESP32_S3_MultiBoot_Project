/*
 * Cyber-Deck: ESP32-S3 N16R8 DevKitC-1 + ILI9341 2.8" + FT6336 (I2C 0x38)
 * Interface de placa do Bruce, baseada em boards/ES3C28P.
 *
 * Pinos iguais ao launcher do multi-boot (include/pinout_config.h):
 *   SPI compartilhado  SCK 12, MISO 13, MOSI 11
 *   Tela               CS 10, DC 9, RST 14, BL 21
 *   MicroSD            CS 5
 *   CC1101             CS 6, GDO0 16
 *   NRF24              CS 7, CE 15
 *   I2C                SDA 8, SCL 18 (touch FT6336 0x38 + PN532 0x24)
 *   Touch              RST 2, INT 17
 *   GPS                RX 44, TX 43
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
#include <Arduino.h>
#include <Wire.h>
#include <globals.h>
#include <interface.h>

#include "launcher_exit.h"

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
#define CD_TOUCH_RST 2
#define CD_TOUCH_INT 17
#define CD_TOUCH_ADDR 0x38
#define CD_BTN_PIN 0 // BOOT da DevKit
#define CD_BTN_ACT LOW

static DeviceTouch touchCfg() {
    DeviceTouch cfg;
    cfg.pin_sda = CD_I2C_SDA;
    cfg.pin_scl = CD_I2C_SCL;
    cfg.pin_rst = CD_TOUCH_RST;
    cfg.pin_irq = CD_TOUCH_INT;
    // Mesma orientacao do ES3C28P (mesmo painel). Rotacao 1 = troca X/Y e espelha Y,
    // igual ao launcher (FT6336_SWAP_XY=1, INVERT_Y=1). Calibrar no aparelho se preciso.
    const bool swapXY[4] = {false, true, false, true};
    const bool mirrorX[4] = {false, false, true, true};
    const bool mirrorY[4] = {false, true, true, false};
    for (int i = 0; i < 4; i++) {
        cfg.SwapXY[i] = swapXY[i];
        cfg.MirrorX[i] = mirrorX[i];
        cfg.MirrorY[i] = mirrorY[i];
    }
    return cfg;
}

void _setup_gpio() {
    // Todos os CS do SPI compartilhado em HIGH antes de qualquer acesso.
    for (int cs : {TFT_CS, CD_SD_CS, CD_CC1101_CS, CD_NRF24_CS}) {
        pinMode(cs, OUTPUT);
        digitalWrite(cs, HIGH);
    }

    pinMode(EXIT_BUTTON_PIN, INPUT_PULLUP); // botao "sair" externo (GPIO 4 para GND)

    bruceConfigPins.sys_i2c = {(gpio_num_t)CD_I2C_SDA, (gpio_num_t)CD_I2C_SCL};
    bruceConfigPins.i2c_bus = {(gpio_num_t)CD_I2C_SDA, (gpio_num_t)CD_I2C_SCL};
    bruceConfigPins.rfTx = CD_CC1101_GDO0;
    bruceConfigPins.rfRx = CD_CC1101_GDO0;
    bruceConfigPins.irTx = 38;
    bruceConfigPins.irRx = 39;
    bruceConfigPins.rotation = 1;
    bruceConfigPins.uart_bus = {(gpio_num_t)44, (gpio_num_t)43}; // rx, tx
    bruceConfigPins.gps_bus = {(gpio_num_t)44, (gpio_num_t)43};  // rx, tx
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
    if (!hal_touch_init(touchCfg(), CD_TOUCH_ADDR)) { Serial.println("Touch IC not Started"); }

    bruceConfigPins.rfModule = CC1101_SPI_MODULE;
    bruceConfigPins.rfidModule = PN532_I2C_MODULE;

    Serial.begin(115200);
}

void _post_setup_gpio() {
    hal_bright_attach(TFT_BL);
    hal_bright_set(TFT_BL, 100);
}

void _setBrightness(uint8_t brightval) { hal_bright_set(TFT_BL, brightval); }

void InputHandler(void) {
    static long tm = 0;

    if (millis() - tm > 200 || LongPress) {
        // "sair" por botao fisico: independe do touch.
        launcher_exit_button_hold(digitalRead(EXIT_BUTTON_PIN) == LOW, millis());
        BruceTouchPoint t{};
        bool down = hal_touch_read(touchCfg(), t);
        // "sair": dedo parado ~1 s no canto inferior direito -> reinicia no launcher.
        launcher_exit_hold(down, (uint16_t)t.x, (uint16_t)t.y, millis());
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
