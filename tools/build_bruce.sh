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

if [ ! -d "$DIR/.git" ]; then
    mkdir -p "$(dirname "$DIR")"
    git clone --filter=blob:none "$BRUCE_REPO" "$DIR"
fi
git -C "$DIR" fetch --depth 1 origin "$BRUCE_COMMIT" 2>/dev/null || true
git -C "$DIR" checkout -q "$BRUCE_COMMIT"
git -C "$DIR" submodule update --init --recursive --depth 1

# Placa Cyber-Deck + cabecalhos do "sair" do launcher
mkdir -p "$DIR/boards/cyberdeck"
cp "$PROJ"/firmwares/bruce/cyberdeck/* "$DIR/boards/cyberdeck/"
cp "$PROJ/include/exit_logic.h" "$PROJ/include/launcher_exit.h" "$DIR/boards/cyberdeck/"

cd "$DIR"
# No Windows (Git Bash) o ESP-IDF do pioarduino recusa rodar com MSYSTEM definido
# ("MSys/Mingw is not supported"); sem ela o build roda normal.
env -u MSYSTEM "$PIO" run -e cyberdeck
ls -l .pio/build/cyberdeck/firmware.bin
