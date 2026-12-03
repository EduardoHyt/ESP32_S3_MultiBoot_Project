#!/bin/bash
# Compila o ESP32 Marauder para a placa Cyber-Deck (Linux; testado no Kali).
# Reproduz o CI do Marauder (.github/workflows/build_parallel.yml, perfil core 3.3.4).
# Uso: tools/build_marauder.sh [diretorio_de_trabalho]   (padrao: ~/fw/marauder-build)
# Saida: <trabalho>/out/esp32_marauder.ino.bin
set -euo pipefail

MARAUDER_REPO=https://github.com/justcallmekoko/ESP32Marauder.git
MARAUDER_COMMIT=d9197cf063cede379104ca8673c2d952d66575a3   # v1.21.0 (main em 2026-11-20)
CORE_VER=3.3.4
FQBN="esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,CDCOnBoot=cdc,PartitionScheme=app3M_fat9M_16MB"

PROJ="$(cd "$(dirname "$0")/.." && pwd)"
WORK="${1:-$HOME/fw/marauder-build}"
SRC="$WORK/ESP32Marauder"
LIBS="$WORK/libs"
BIN="$HOME/.local/bin"
CLI="$BIN/arduino-cli"
mkdir -p "$WORK" "$LIBS" "$BIN"

# 1. arduino-cli
if [ ! -x "$CLI" ]; then
    curl -fsSL https://downloads.arduino.cc/arduino-cli/arduino-cli_latest_Linux_64bit.tar.gz \
        | tar -xz -C "$BIN" arduino-cli
fi
"$CLI" version

# 2. Core ESP32 (mesmo pacote que o CI usa)
URL="https://github.com/espressif/arduino-esp32/releases/download/$CORE_VER/package_esp32_dev_index.json"
"$CLI" core update-index --additional-urls "$URL"
"$CLI" core install "esp32:esp32@$CORE_VER" --additional-urls "$URL"

# Ajustes do CI no platform.txt (idempotentes)
for f in $(find "$HOME/.arduino15/packages/esp32/hardware/esp32/" -name platform.txt); do
    grep -q -- "-Wl,-zmuldefs" "$f" || sed -i 's/compiler.c.elf.extra_flags=/compiler.c.elf.extra_flags=-Wl,-zmuldefs /' "$f"
done
# ATENCAO: troca -fexceptions por -fno-exceptions no core GLOBAL (~/.arduino15), o que afeta
# qualquer outro projeto Arduino ESP32 desta maquina. O original fica em cpp_flags.orig-cyberdeck;
# para desfazer: cp cpp_flags.orig-cyberdeck cpp_flags (em cada pasta abaixo).
for f in $(find "$HOME/.arduino15/packages/esp32/tools/esp32-arduino-libs/" -name cpp_flags); do
    if grep -q -- "-fexceptions" "$f"; then
        cp -n "$f" "$f.orig-cyberdeck"
        echo "AVISO: alterando $f (backup: $f.orig-cyberdeck)"
        sed -i 's/-fexceptions/-fno-exceptions/g' "$f"
    fi
done

# 3. Codigo do Marauder
if [ ! -d "$SRC/.git" ]; then git clone --filter=blob:none "$MARAUDER_REPO" "$SRC"; fi
git -C "$SRC" fetch --depth 1 origin "$MARAUDER_COMMIT" 2>/dev/null || true
git -C "$SRC" checkout -q -f "$MARAUDER_COMMIT"

# 4. Bibliotecas nas versoes do CI
lib() { # nome repo ref
    if [ ! -d "$LIBS/$1" ]; then git clone -q --depth 1 --branch "$3" "https://github.com/$2.git" "$LIBS/$1"; fi
}
lib ESP32Ping            marian-craciunescu/ESP32Ping   1.6
lib AsyncTCP             ESP32Async/AsyncTCP            v3.4.8
lib MicroNMEA            stevemarple/MicroNMEA          v2.0.6
lib ESPAsyncWebServer    ESP32Async/ESPAsyncWebServer   v3.8.1
lib TFT_eSPI             Bodmer/TFT_eSPI                V2.5.34
lib XPT2046_Touchscreen  PaulStoffregen/XPT2046_Touchscreen v1.4
lib lv_arduino           lvgl/lv_arduino                3.0.0
lib JPEGDecoder          Bodmer/JPEGDecoder             1.8.0
lib NimBLE-Arduino       h2zero/NimBLE-Arduino          2.3.8
lib Adafruit_NeoPixel    adafruit/Adafruit_NeoPixel     1.12.0
lib ArduinoJson          bblanchon/ArduinoJson          v6.18.2
lib LinkedList           ivanseidel/LinkedList          v1.3.3
lib EspSoftwareSerial    plerup/espsoftwareserial       8.1.0
lib Adafruit_BusIO       adafruit/Adafruit_BusIO        1.15.0
lib Adafruit_MAX1704X    adafruit/Adafruit_MAX1704X     1.0.2
rm -rf "$LIBS/Adafruit_TCA8418" && cp -r "$SRC/libraries/Adafruit_TCA8418" "$LIBS/"

# 5. TFT_eSPI com o setup do Cyber-Deck (como o CI: User_Setup_Select.h do Marauder)
cp "$SRC"/User*.h "$LIBS/TFT_eSPI/"
cp "$PROJ/firmwares/marauder/User_Setup_cyberdeck.h" "$LIBS/TFT_eSPI/"
sed -i 's|^//#include <User_Setup_marauder_t_dongle_c5.h>|&\n#include <User_Setup_cyberdeck.h>|' "$LIBS/TFT_eSPI/User_Setup_Select.h"
grep -qx '#include <User_Setup_cyberdeck.h>' "$LIBS/TFT_eSPI/User_Setup_Select.h"

# 6. Placa Cyber-Deck + "sair"
python3 "$PROJ/firmwares/marauder/patch_marauder.py" "$SRC" "$PROJ/include"

# 7. Compilar
"$CLI" compile --fqbn "$FQBN" --warnings none \
    --libraries "$LIBS" \
    --build-property "compiler.cpp.extra_flags=-DMARAUDER_CYBERDECK" \
    --output-dir "$WORK/out" "$SRC/esp32_marauder"
ls -l "$WORK/out/esp32_marauder.ino.bin"
