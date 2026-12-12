// TFT_eSPI - Cyber-Deck (ESP32-S3 N16R8 + ST7789 2.8" "TPM408-2.8"). Pinos iguais ao launcher.
// Mesmo ajuste de cor do launcher (platformio.ini): sem inversao e ordem BGR.
// Touch resistivo XPT2046 no mesmo SPI (T_CS no GPIO 2), lido pelo proprio TFT_eSPI
// (getTouch), como na CYD Guition. Calibracao: patch_marauder.py (setCalData).
#define ST7789_DRIVER
#define TFT_INVERSION_OFF
#define TFT_RGB_ORDER TFT_BGR

#define TFT_WIDTH  240
#define TFT_HEIGHT 320

#define TFT_MISO 13
#define TFT_MOSI 11
#define TFT_SCLK 12
#define TFT_CS   10
#define TFT_DC    9
#define TFT_RST  14
#define TFT_BL   21
#define TFT_BACKLIGHT_ON HIGH

#define TOUCH_CS 2

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_GFXFF
#define SMOOTH_FONT

#define SPI_FREQUENCY       27000000
#define SPI_READ_FREQUENCY  20000000
#define SPI_TOUCH_FREQUENCY  2500000

// TFT_eSPI 2.5.34 no S3 com core 3.x: com USE_HSPI_PORT a tela fica no SPI3 (SPIClass(HSPI)
// e registradores do SPI3, coerentes). O SD usa o mesmo SPIClass (TFT_eSPI::getSPIinstance,
// patch no SDInterface.cpp): nada mais pode abrir outro SPI nestes pinos.
#define USE_HSPI_PORT
