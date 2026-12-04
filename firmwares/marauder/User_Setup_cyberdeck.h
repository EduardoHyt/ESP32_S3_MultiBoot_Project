// TFT_eSPI - Cyber-Deck (ESP32-S3 N16R8 + ILI9341 2.8"). Pinos iguais ao launcher.
// O touch e o FT6336 por I2C (HAS_CAP_TOUCH no Marauder), entao TOUCH_CS nao e definido.
#define ILI9341_DRIVER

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

// TFT_eSPI 2.5.x no S3 com core 3.x: HSPI evita o crash conhecido no tft.init().
#define USE_HSPI_PORT
