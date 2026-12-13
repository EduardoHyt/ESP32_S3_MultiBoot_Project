#ifndef PINOUT_CONFIG_H
#define PINOUT_CONFIG_H

// ==========================================
// ESP32-S3 N16R8 UNIFIED HARDWARE PINOUT
// ==========================================

// --- Shared SPI Bus (TFT + SD + RF) ---
// Nota: Use resistores pull-up de 10k Ohm nos pinos CS para evitar conflito no boot
#define PIN_SPI_MOSI     11
#define PIN_SPI_MISO     13
#define PIN_SPI_SCLK     12

// --- Chip Selects (CS) ---
#define PIN_TFT_CS       10
#define PIN_TFT_DC        9
#define PIN_TFT_RST      14
#define PIN_TFT_BL       21
#define PIN_SD_CS         5
#define PIN_CC1101_CS     6
#define PIN_NRF24_CS      7
#define PIN_NRF24_CE     15

// --- GDO / IRQ Pins ---
#define PIN_CC1101_GDO0  16
// T_IRQ do XPT2046: sem ligacao (o codigo le o toque por pressao).

// --- I2C Bus (PN532 NFC/RFID @0x24) ---
#define PIN_I2C_SDA       8
#define PIN_I2C_SCL      18
// Touch XPT2046 no SPI compartilhado (T_CLK 12, T_DIN 11, T_DO 13); igual ao TOUCH_CS do platformio.ini
#define PIN_TOUCH_CS      2

// --- UART1 (u-blox NEO-M8L-01A-81 GPS) ---
// So o fio TX do GPS e ligado. Fora do 43/44: sao a UART0 do CH343 (USB "COM"), e o GPS ali
// atrapalhava a gravacao e o log.
#define PIN_GPS_RX       17  // Conectar ao TX do GPS
#define PIN_GPS_TX       (-1)  // RX do GPS sem ligacao: ninguem envia nada a ele

// --- Infrared (IR TX / RX) ---
#define PIN_IR_TX        38
#define PIN_IR_RX        39

// --- Botao "sair" (opcional): GPIO 4 para GND, segurar ~1 s volta ao launcher ---
// O valor usado pelo codigo e EXIT_BUTTON_PIN em exit_logic.h (compartilhado com os firmwares).
#define PIN_EXIT_BTN      4

// --- Joystick 5D JY50 (COM no GND, chaves ativas em LOW, INPUT_PULLUP) ---
// O modulo e so chaves (sem alimentacao). COM nunca no VCC: no 5V queimaria o pino (3,3 V).
// Modulo girado na caixa: troque os numeros abaixo em vez de cruzar fios.
// O RST do modulo vai no GPIO 4 (PIN_EXIT_BTN): no launcher = voltar; nos firmwares,
// segurar ~1 s = sair. O SET fica sem ligacao.
// Na DevKitC-1 v1.0 o GPIO 48 tambem liga no LED RGB: nao usar o 48 como saida de LED.
#define PIN_JOY_UP       40
#define PIN_JOY_DOWN     41
#define PIN_JOY_LEFT     42
#define PIN_JOY_RIGHT    47
#define PIN_JOY_MID      48

// --- Battery ADC ---
#define PIN_BAT_ADC       1

#endif // PINOUT_CONFIG_H
