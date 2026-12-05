"""Aplica a placa Cyber-Deck num checkout do ESP32 Marauder.

Uso: python patch_marauder.py <dir_do_marauder> <dir_include_do_projeto>

- configs.h: MARAUDER_CYBERDECK herda o layout da CYD 2.8" (MARAUDER_CYD_GUITION, tela em pe
  240x320) e sobrescreve no fim do arquivo so o que muda (touch FT6336, I2C, GPS, SD, LED),
  no mesmo padrao que o proprio Marauder usa para a Waveshare C5 3.5.
- ft6336.h e loop() do .ino: "sair" por toque longo no canto inferior direito e por botao fisico
  (GPIO 4), via launcher_exit.h / cyberdeck_exit.h.
- SDInterface.cpp: desliga a atualizacao pelo SD (runUpdate). Ela grava na particao OTA
  seguinte a do Marauder (app3 -> app4), que nao e dele; atualize pelo PC (flash_firmwares.py).
- Copia exit_logic.h, launcher_exit.h e cyberdeck_exit.h para o sketch.
Idempotente: rodar de novo nao duplica nada.
"""
import io
import os
import shutil
import sys

MARK = "MARAUDER_CYBERDECK"

ALIAS = """  // Cyber-Deck (multi-boot): ESP32-S3 N16R8 + ILI9341 2.8" + FT6336. Herda o layout da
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
  // LED RGB da CYD usa 4/16/17; aqui 16 e o GDO0 do CC1101 e 17 o INT do touch.
  #ifdef HAS_FLIPPER_LED
    #undef HAS_FLIPPER_LED
  #endif
  // Touch capacitivo FT6336 no I2C compartilhado com o PN532.
  #define HAS_CAP_TOUCH
  #undef I2C_SDA
  #undef I2C_SCL
  #define I2C_SDA 8
  #define I2C_SCL 18
  #define CTP_SDA 8
  #define CTP_SCL 18
  #define CTP_RST 2
  #define CTP_INT 17
  // GPS NEO-M8N: placa transmite no 43 e recebe no 44.
  #undef GPS_TX
  #undef GPS_RX
  #define GPS_TX 43
  #define GPS_RX 44
  // MicroSD no SPI compartilhado com a tela.
  #undef SD_CS
  #define SD_CS 5
  #define SD_SCK 12
  #define SD_MISO 13
  #define SD_MOSI 11
#endif

#endif
"""

FT_OLD = """    uint8_t data[7];
    if (!_ft6336_read(FT6336_TD_STATUS, data, 7)) return -1;
    if ((data[0] & 0x0F) == 0) return 0;
    *raw_x = ((uint16_t)(data[1] & 0x0F) << 8) | data[2];
    *raw_y = ((uint16_t)(data[3] & 0x0F) << 8) | data[4];
    return 1;
#endif"""

FT_NEW = """    CYBERDECK_EXIT_BUTTON();
    uint8_t data[7];
    if (!_ft6336_read(FT6336_TD_STATUS, data, 7)) return -1;
    if ((data[0] & 0x0F) == 0) {
        CYBERDECK_EXIT_HOLD(false, 0, 0);
        return 0;
    }
    *raw_x = ((uint16_t)(data[1] & 0x0F) << 8) | data[2];
    *raw_y = ((uint16_t)(data[3] & 0x0F) << 8) | data[4];
    CYBERDECK_EXIT_HOLD(true, *raw_x, *raw_y);
    return 1;
#endif"""

FT_HOOK = """#include <Wire.h>
#include "ws_c5_exio.h"

// Cyber-Deck: segurar ~1 s no canto inferior direito volta ao launcher do multi-boot.
// Coordenadas cruas do painel = tela em pe (rotacao 0, 240x320), que o Marauder usa.
// O botao fisico (cyberdeck_exit.h) tambem e lido no loop() do esp32_marauder.ino.
#include "cyberdeck_exit.h"
#ifdef MARAUDER_CYBERDECK
  #define CYBERDECK_EXIT_HOLD(down, x, y) launcher_exit_hold_wh((down), (x), (y), millis(), TFT_WIDTH, TFT_HEIGHT)
#else
  #define CYBERDECK_EXIT_HOLD(down, x, y)
#endif"""

# loop() do Marauder: le o botao fisico mesmo sem touch (trechos de esp32_marauder.ino)
INO_INCLUDE_OLD = '#include "configs.h"\n'
INO_INCLUDE_NEW = '#include "configs.h"\n#include "cyberdeck_exit.h"\n'
INO_LOOP_OLD = "void loop()\n{\n  currentTime = millis();"
INO_LOOP_NEW = "void loop()\n{\n  CYBERDECK_EXIT_BUTTON();\n  currentTime = millis();"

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
    s = io.open(os.path.join(sketch, "ft6336.h"), encoding="utf-8").read()
    if "CYBERDECK_EXIT_BUTTON" not in s:
        for old, new in [('#include <Wire.h>\n#include "ws_c5_exio.h"', FT_HOOK), (FT_OLD, FT_NEW)]:
            if old not in s:
                raise SystemExit("trecho nao encontrado em ft6336.h: %r" % old[:60])
            s = s.replace(old, new, 1)
        io.open(os.path.join(sketch, "ft6336.h"), "w", encoding="utf-8", newline="\n").write(s)
    ino_path = os.path.join(sketch, "esp32_marauder.ino")
    ino = io.open(ino_path, encoding="utf-8").read()
    if "cyberdeck_exit.h" not in ino:
        for old, new in [(INO_INCLUDE_OLD, INO_INCLUDE_NEW), (INO_LOOP_OLD, INO_LOOP_NEW)]:
            if old not in ino:
                raise SystemExit("trecho nao encontrado em esp32_marauder.ino: %r" % old[:60])
            ino = ino.replace(old, new, 1)
        io.open(ino_path, "w", encoding="utf-8", newline="\n").write(ino)
    patch_file(os.path.join(sketch, "SDInterface.cpp"), [(SD_UPDATE_OLD, SD_UPDATE_NEW, False)])
    for name in ("exit_logic.h", "launcher_exit.h"):
        shutil.copy(os.path.join(include, name), os.path.join(sketch, name))
    shutil.copy(os.path.join(os.path.dirname(os.path.abspath(__file__)), "cyberdeck_exit.h"), sketch)
    print("Marauder preparado para o Cyber-Deck")


if __name__ == "__main__":
    main()
