"""Aplica a placa Cyber-Deck num checkout do ESP32 Marauder.

Uso: python patch_marauder.py <dir_do_marauder> <dir_include_do_projeto>

- configs.h: MARAUDER_CYBERDECK herda o layout da CYD 2.8" (MARAUDER_CYD_GUITION, tela em pe
  240x320) e sobrescreve no fim do arquivo so o que muda (I2C, GPS, SD, LED), no mesmo padrao
  que o proprio Marauder usa para a Waveshare C5 3.5.
- Display.cpp: touch resistivo XPT2046 pelo TFT_eSPI (como a Guition), com a calibracao do
  launcher (XPT_CAL_* de include/xpt2046.h) convertida para o setTouch; e o "sair" por toque
  longo no canto inferior direito e pelo botao fisico (GPIO 4), via cyberdeck_exit.h.
- loop() do .ino: tambem le o botao fisico.
- SDInterface.cpp: SD no mesmo SPIClass da tela (TFT_eSPI::getSPIinstance) e atualizacao pelo
  SD desligada (runUpdate). Ela grava na particao OTA seguinte a do Marauder (app3 -> app4),
  que nao e dele; atualize pelo PC (flash_firmwares.py).
- WiFiScan.cpp: BLE Spam sem init/deinit por pacote (inicia o NimBLE uma vez e troca so o
  endereco por setOwnAddr); o init/deinit por pacote reiniciava a placa (watchdog do radio).
- MenuFunctions.cpp: esquerda/RST do joystick voltam ao menu anterior; cima, baixo, MID e
  direita entram pela leitura do touch (cyberdeck_exit.h).
- settings.cpp: SPIFFS na particao "marauder" (a "spiffs" e do Bruce).
- .ino: nao confirma o app no boot; qualquer reinicio volta ao launcher (rollback).
- Copia exit_logic.h, launcher_exit.h, screen_layout.h, joystick_logic.h e cyberdeck_exit.h
  para o sketch.
Idempotente: rodar de novo nao duplica nada.
"""
import io
import os
import re
import shutil
import sys

MARK = "MARAUDER_CYBERDECK"

ALIAS = """  // Cyber-Deck (multi-boot): ESP32-S3 N16R8 + ST7789 2.8" + XPT2046. Herda o layout da
  // CYD 2.8" (tela em pe 240x320) e sobrescreve os pinos no fim deste arquivo.
  //#define MARAUDER_CYBERDECK
  #ifdef MARAUDER_CYBERDECK
    #define MARAUDER_CYD_GUITION
    #define MARAUDER_CYBERDECK_OVERRIDE
    // A CYD compila no core 2.0.11; aqui e o core 3.x (como as placas S3 do Marauder).
    #define HAS_IDF_3
    #define HAS_NIMBLE_2
  #endif
  //// END BOARD TARGETS"""

OVERRIDE = """
//// Cyber-Deck: pinos iguais ao launcher do multi-boot (include/pinout_config.h)
#ifdef MARAUDER_CYBERDECK_OVERRIDE
  #undef HARDWARE_NAME
  #define HARDWARE_NAME "Cyber-Deck"
  // LED RGB da CYD usa 4/16/17; aqui 4 e o botao de sair e 16 o GDO0 do CC1101.
  #ifdef HAS_FLIPPER_LED
    #undef HAS_FLIPPER_LED
  #endif
  // Touch XPT2046 pelo TFT_eSPI (TOUCH_CS no User_Setup_cyberdeck.h), como na Guition.
  // I2C (PN532).
  #undef I2C_SDA
  #undef I2C_SCL
  #define I2C_SDA 8
  #define I2C_SCL 18
  // GPS NEO-M8L: no Marauder, GPS_TX e o TX do modulo (a entrada da placa). GPS_RX sem ligacao:
  // assim o Marauder nao muda a velocidade do GPS para 115200 (o launcher le a 9600).
  #undef GPS_TX
  #undef GPS_RX
  #define GPS_TX 17
  #define GPS_RX -1
  // MicroSD no SPI compartilhado com a tela.
  #undef SD_CS
  #define SD_CS 5
  #define SD_SCK 12
  #define SD_MISO 13
  #define SD_MOSI 11
#endif

#endif
"""

# Display.cpp: o "sair" junto da leitura do touch (coordenadas ja na rotacao da tela).
DISP_INC_OLD = '#include "Display.h"\n'
DISP_INC_NEW = '#include "Display.h"\n#include "cyberdeck_exit.h"\n'
TOUCH_OLD = "        return this->tft.getTouch(x, y, threshold);\n"
TOUCH_NEW = """        #ifdef MARAUDER_CYBERDECK
        {
          // Cyber-Deck: segurar ~1 s no canto inferior direito volta ao launcher.
          CYBERDECK_EXIT_BUTTON();
          uint8_t touched = this->tft.getTouch(x, y, threshold);
          launcher_exit_hold_wh(touched != 0, *x, *y, millis(), this->tft.width(), this->tft.height());
          // Joystick segurado = toque na faixa cima / selecionar / baixo.
          if (!touched && cyberdeck_joy_touch(x, y)) touched = 1;
          return touched;
        }
        #else
        return this->tft.getTouch(x, y, threshold);
        #endif
"""
# MenuFunctions.cpp: esquerda/RST do joystick voltam ao menu anterior (como o Backspace da Cardputer).
MENU_INC_OLD = '#include "MenuFunctions.h"\n'
MENU_INC_NEW = '#include "MenuFunctions.h"\n#include "cyberdeck_exit.h"\n'
MENU_BACK_OLD = "  this->updateMenuMarquee(currentTime);\n"
MENU_BACK_NEW = MENU_BACK_OLD + """
  #ifdef MARAUDER_CYBERDECK
    CYBERDECK_EXIT_BUTTON();
    if (cyberdeck_joy_back() && wifi_scan_obj.currentScanMode == WIFI_SCAN_OFF &&
        current_menu->parentMenu != NULL) {
      this->changeMenu(current_menu->parentMenu, true);
      return;
    }
  #endif
"""

# setCalData: primeira opcao das listas de retrato e de paisagem (a TFT_DIY da Guition vem depois).
CAL_PORTRAIT_OLD = "      #ifdef TFT_SHIELD\n        uint16_t calData[5] = { 275, 3494, 361, 3528, 4 };"
CAL_LANDSCAPE_OLD = "      #ifdef TFT_SHIELD\n        uint16_t calData[5] = { 391, 3491, 266, 3505, 7 };"


def cal_new(old, values):
    return ("      #if defined(MARAUDER_CYBERDECK)\n"
            "        uint16_t calData[5] = { %d, %d, %d, %d, %d };  // Cyber-Deck: XPT_CAL_* do launcher\n"
            "      #elif defined(TFT_SHIELD)" % values) + old[len("      #ifdef TFT_SHIELD"):]


def touch_cal(include):
    """XPT_CAL_* do launcher (rotacao 1, 320x240) -> setTouch do TFT_eSPI em retrato e paisagem.

    O launcher le os mesmos valores crus do TFT_eSPI (getTouchRaw). Formato do setTouch:
    {x0, faixa x, y0, faixa y, bit0 = usa o Y cru para a tela X, bit1 = inverte X, bit2 = inverte Y}.
    Retrato (rotacao 0) = paisagem girada: px = 239 - ly, py = lx."""
    text = io.open(os.path.join(include, "xpt2046.h"), encoding="utf-8").read()

    def v(name):
        return int(re.search(r"#define XPT_CAL_%s\s+(\d+)" % name, text).group(1))

    x0, x1, y0, y1 = v("X_MIN"), v("X_MAX"), v("Y_MIN"), v("Y_MAX")
    swap, inv_x, inv_y = v("SWAP_XY") != 0, v("INVERT_X") != 0, v("INVERT_Y") != 0
    landscape = (x0, x1 - x0, y0, y1 - y0, int(swap) | int(inv_x) << 1 | int(inv_y) << 2)
    portrait = (y0, y1 - y0, x0, x1 - x0, int(not swap) | int(not inv_y) << 1 | int(inv_x) << 2)
    return portrait, landscape


# loop() do Marauder: le o botao fisico mesmo sem touch (trechos de esp32_marauder.ino)
INO_INCLUDE_OLD = '#include "configs.h"\n'
INO_INCLUDE_NEW = ('#include "configs.h"\n#include "cyberdeck_exit.h"\n'
                   "// Cyber-Deck: sem confirmar o app, qualquer reinicio volta ao launcher (rollback).\n"
                   'extern "C" bool verifyRollbackLater() { return true; }\n')
INO_LOOP_OLD = "void loop()\n{\n  currentTime = millis();"
INO_LOOP_NEW = "void loop()\n{\n  CYBERDECK_EXIT_BUTTON();\n  currentTime = millis();"

# SD no SPIClass da tela: um 2o begin nos mesmos pinos (SPI global) derruba o barramento
SD_BEGIN_OLD = "    #else\n      if (!SD.begin(SD_CS)) {\n"
SD_BEGIN_NEW = ("    #elif defined(MARAUDER_CYBERDECK)\n"
                "      // Cyber-Deck: mesmo SPI da tela (o SPI global nos mesmos pinos derrubaria o barramento)\n"
                "      if (!SD.begin(SD_CS, TFT_eSPI::getSPIinstance())) {\n") + SD_BEGIN_OLD

BLE_SPAM_OLD = (
    'void WiFiScan::executeBLESpam(EBLEPayloadType type) {\n  #ifdef HAS_BT\n    uint32_t now_time = millis();\n'
)
BLE_SPAM_NEW = (
    'void WiFiScan::executeBLESpam(EBLEPayloadType type) {\n  #ifdef HAS_BT\n  #ifdef MARAUDER_CYBERDECK\n    // Cyber-Deck: inicia o NimBLE UMA vez e so troca o endereco aleatorio por pacote\n    // (setOwnAddr). O init/deinit por pacote do upstream estressa o radio e um watchdog\n    // reinicia a placa (rst:0xc em wdev_dump_rx_linked_list). shutdownBLE() desliga ao parar.\n    {\n      uint8_t cdMac[6];\n      generateRandomMac(cdMac);\n      cdMac[5] |= 0xC0;  // aleatorio estatico: ble_hs_id_set_rnd exige os 2 bits do topo em 1\n      if (!this->ble_initialized) {\n        NimBLEDevice::init("");\n        #ifdef HAS_NIMBLE_2\n          if (!NimBLEDevice::setPower(20))\n            Serial.println("Failed to set NimBLE output power");\n        #endif\n        NimBLEDevice::setOwnAddr(cdMac);\n        NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM);\n        NimBLEServer *pServer = NimBLEDevice::createServer();\n        pAdvertising = pServer->getAdvertising();\n        this->ble_initialized = true;\n      } else {\n        NimBLEDevice::setOwnAddr(cdMac);\n      }\n      NimBLEAdvertisementData advertisementData = this->GetUniversalAdvertisementData(type);\n      pAdvertising->setAdvertisementData(advertisementData);\n      pAdvertising->start();\n      delay(10);\n      pAdvertising->stop();\n    }\n    return;\n  #endif\n    uint32_t now_time = millis();\n'
)

# settings.cpp: SPIFFS na particao propria (a "spiffs" e o LittleFS do Bruce)
SPIFFS_OLD = "  if (!SPIFFS.begin(FORMAT_SPIFFS_IF_FAILED)) {\n"
SPIFFS_NEW = ("  #ifdef MARAUDER_CYBERDECK\n"
              '  if (!SPIFFS.begin(FORMAT_SPIFFS_IF_FAILED, "/spiffs", 10, "marauder")) {\n'
              "  #else\n" + SPIFFS_OLD + "  #endif\n")

# SDInterface::runUpdate: sai antes de abrir o .bin (o menu cai em "update falhou", que tem voltar).
SD_UPDATE_OLD = "void SDInterface::runUpdate(String file_name) {\n"
SD_UPDATE_NEW = SD_UPDATE_OLD + """  #ifdef MARAUDER_CYBERDECK
    // Cyber-Deck (multi-boot): o update do Marauder grava na particao OTA seguinte (app4),
    // que nao e dele. Atualize pelo PC (tools/flash_firmwares.py).
    Serial.println(F("Update pelo SD desativado no Cyber-Deck: use o PC"));
    #ifdef HAS_SCREEN
      display_obj.tft.setTextWrap(false);
      display_obj.tft.setFreeFont(NULL);
      display_obj.tft.setCursor(0, TFT_HEIGHT / 3);
      display_obj.tft.setTextSize(1);
      display_obj.tft.setTextColor(TFT_YELLOW);
      display_obj.tft.println("Update pelo SD desativado.");
      display_obj.tft.println("Atualize pelo PC.");
    #endif
    return;
  #endif
"""


def patch_file(path, edits):
    s = io.open(path, encoding="utf-8").read()
    if MARK in s:
        return False
    for old, new, last in edits:
        if old not in s:
            raise SystemExit("trecho nao encontrado em %s: %r" % (path, old[:60]))
        if last:
            i = s.rindex(old)
            s = s[:i] + new + s[i + len(old):]
        else:
            s = s.replace(old, new, 1)
    io.open(path, "w", encoding="utf-8", newline="\n").write(s)
    return True


def main():
    root, include = sys.argv[1], sys.argv[2]
    sketch = os.path.join(root, "esp32_marauder")
    patch_file(os.path.join(sketch, "configs.h"), [
        ("  //// END BOARD TARGETS", ALIAS, False),
        ("\n#endif\n", OVERRIDE, True),
    ])
    portrait, landscape = touch_cal(include)
    patch_file(os.path.join(sketch, "Display.cpp"), [
        (DISP_INC_OLD, DISP_INC_NEW, False),
        (TOUCH_OLD, TOUCH_NEW, False),
        (CAL_PORTRAIT_OLD, cal_new(CAL_PORTRAIT_OLD, portrait), False),
        (CAL_LANDSCAPE_OLD, cal_new(CAL_LANDSCAPE_OLD, landscape), False),
    ])
    patch_file(os.path.join(sketch, "WiFiScan.cpp"), [
        (BLE_SPAM_OLD, BLE_SPAM_NEW, False),
    ])
    patch_file(os.path.join(sketch, "MenuFunctions.cpp"), [
        (MENU_INC_OLD, MENU_INC_NEW, False),
        (MENU_BACK_OLD, MENU_BACK_NEW, False),
    ])
    ino_path = os.path.join(sketch, "esp32_marauder.ino")
    ino = io.open(ino_path, encoding="utf-8").read()
    if "cyberdeck_exit.h" not in ino:
        for old, new in [(INO_INCLUDE_OLD, INO_INCLUDE_NEW), (INO_LOOP_OLD, INO_LOOP_NEW)]:
            if old not in ino:
                raise SystemExit("trecho nao encontrado em esp32_marauder.ino: %r" % old[:60])
            ino = ino.replace(old, new, 1)
        io.open(ino_path, "w", encoding="utf-8", newline="\n").write(ino)
    patch_file(os.path.join(sketch, "SDInterface.cpp"), [
        (SD_BEGIN_OLD, SD_BEGIN_NEW, False),
        (SD_UPDATE_OLD, SD_UPDATE_NEW, False),
    ])
    patch_file(os.path.join(sketch, "settings.cpp"), [
        (SPIFFS_OLD, SPIFFS_NEW, False),
    ])
    for name in ("exit_logic.h", "launcher_exit.h", "screen_layout.h", "joystick_logic.h"):
        shutil.copy(os.path.join(include, name), os.path.join(sketch, name))
    shutil.copy(os.path.join(os.path.dirname(os.path.abspath(__file__)), "cyberdeck_exit.h"), sketch)
    print("Marauder preparado para o Cyber-Deck")


if __name__ == "__main__":
    main()
