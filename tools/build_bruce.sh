#!/bin/bash
# Compila o Bruce para a placa Cyber-Deck (Linux/Kali, ou Windows pelo Git Bash).
# Uso: tools/build_bruce.sh [diretorio_do_bruce]   (padrao: ~/fw/bruce)
# Saida: <bruce>/.pio/build/cyberdeck/firmware.bin
set -euo pipefail

BRUCE_REPO=https://github.com/BruceDevices/firmware.git
BRUCE_COMMIT=2b6ba4d490bfcf94ce2574c6154537dbd5838c3d   # main em 2026-11-12, usado na pesquisa
PROJ="$(cd "$(dirname "$0")/.." && pwd)"
DIR="${1:-$HOME/fw/bruce}"
PIO="${PIO:-$HOME/.local/bin/pio}"
# Windows: o pio do PlatformIO fica no penv
[ -x "$PIO" ] || PIO="$HOME/.platformio/penv/Scripts/pio.exe"
# o python3 do Windows pode ser o atalho da Store (nao roda): testa de verdade
PY="${PY:-python3}"
"$PY" -c "" >/dev/null 2>&1 || PY="$HOME/.platformio/penv/Scripts/python.exe"

if [ ! -d "$DIR/.git" ]; then
    mkdir -p "$(dirname "$DIR")"
    git clone --filter=blob:none "$BRUCE_REPO" "$DIR"
fi
# O clone ja traz o historico; so busca se o commit fixado ainda nao estiver nele
git -C "$DIR" cat-file -e "$BRUCE_COMMIT^{commit}" 2>/dev/null || git -C "$DIR" fetch origin "$BRUCE_COMMIT"
# -f descarta o patch de uma rodada anterior (senao, ao trocar o BRUCE_COMMIT, o checkout
# recusa por causa dos arquivos alterados); o patch e aplicado de novo abaixo.
git -C "$DIR" checkout -q -f "$BRUCE_COMMIT"
git -C "$DIR" submodule update --init --recursive --depth 1

# Placa Cyber-Deck + cabecalhos do "sair" do launcher
# boards/cyberdeck nao e do Bruce (o checkout nao mexe): sem apagar, sobraria arquivo antigo
rm -rf "$DIR/boards/cyberdeck"
mkdir -p "$DIR/boards/cyberdeck"
cp "$PROJ"/firmwares/bruce/cyberdeck/* "$DIR/boards/cyberdeck/"
cp "$PROJ/include/exit_logic.h" "$PROJ/include/launcher_exit.h" "$PROJ/include/screen_layout.h" "$PROJ/include/joystick_logic.h" "$DIR/boards/cyberdeck/"

# Ajustes no codigo do Bruce (BLE e joystick no teclado); o checkout -f acima ja partiu do zero
"$PY" "$PROJ/firmwares/bruce/patch_bruce.py" "$DIR"

cd "$DIR"
# No Windows (Git Bash) o ESP-IDF do pioarduino recusa rodar com MSYSTEM definido
# ("MSys/Mingw is not supported"); sem ela o build roda normal.
env -u MSYSTEM "$PIO" run -e cyberdeck
ls -l .pio/build/cyberdeck/firmware.bin
