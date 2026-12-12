#!/bin/bash
# Compila o Ghost ESP para a placa Cyber-Deck (Linux/Kali, ou Windows pelo Git Bash).
# Precisa do ESP-IDF v6.1:
#   Linux:   rode com o ambiente carregado (". $IDF_PATH/export.sh").
#   Windows: instale com o EIM (winget install Espressif.EIM-CLI;
#            eim install -i v6.1 -t esp32s3 -p C:\esp). O script chama o PowerShell
#            com o script de ativacao (IDF_ACTIVATE, padrao:
#            C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1).
#            O idf.py recusa rodar dentro do Git Bash ("MSys/Mingw is not supported").
# Uso: tools/build_ghost.sh [diretorio_do_ghost]   (padrao: ~/fw/ghost; no Windows use C:/fw/ghost)
# Saida: firmwares/bin/ghost-cyberdeck.bin (gravar com flash_firmwares.py --ghost)
set -euo pipefail

GHOST_REPO=https://github.com/GhostESP-Revival/GhostESP.git
GHOST_COMMIT=51b5c8beeda98496792f8f1d998002d9ab47831e   # tag v2.2.3-pre4 (2026-11-16; antes v2.2.2, 98d92efb)
# Base da placa; os overrides do Cyber-Deck vao depois dela no sdkconfig.defaults
BASE_CONFIG=configs/sdkconfig.crowpanel_advance28

PROJ="$(cd "$(dirname "$0")/.." && pwd)"
DIR="${1:-$HOME/fw/ghost}"
case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) WIN=1; PY=python ;;
    *) WIN=0; PY=python3 ;;
esac
# No Windows o "python" pode ser o atalho da Microsoft Store (so abre a loja); cai no
# Python do PlatformIO. So e usado para rodar o patch_ghost.py (o build usa o idf.py).
"$PY" -c "" >/dev/null 2>&1 || PY="$HOME/.platformio/penv/Scripts/python.exe"
# Caminhos longos do Ghost estouram o limite do Windows sem core.longpaths
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.longpaths GIT_CONFIG_VALUE_0=true

if [ ! -d "$DIR/.git" ]; then
    mkdir -p "$(dirname "$DIR")"
    git clone --filter=blob:none "$GHOST_REPO" "$DIR"
fi
# O clone ja traz o historico; so busca se o commit fixado ainda nao estiver nele
git -C "$DIR" cat-file -e "$GHOST_COMMIT^{commit}" 2>/dev/null || git -C "$DIR" fetch origin "$GHOST_COMMIT"
# -f descarta o patch de uma rodada anterior; o patch e aplicado de novo abaixo.
# (O unico submodulo, plugins/examples/doom_port, nao entra no firmware.)
git -C "$DIR" checkout -q -f "$GHOST_COMMIT"
# main/cyberdeck nao e do Ghost (o checkout nao mexe): sem apagar, sobraria arquivo de uma rodada antiga
rm -rf "$DIR/main/cyberdeck"

# O CMake do Ghost le um unico sdkconfig.defaults (como no CI dele). Base + overrides:
# numa mesma lista de defaults a ultima atribuicao de cada chave vence.
cat "$DIR/$BASE_CONFIG" "$PROJ/firmwares/ghost/sdkconfig.cyberdeck" > "$DIR/sdkconfig.defaults"
rm -f "$DIR/sdkconfig"   # forca gerar de novo a partir dos defaults
# set-target ja faz fullclean, mas recusa uma pasta build de um cmake que falhou
rm -rf "$DIR/build"
"$PY" "$PROJ/firmwares/ghost/patch_ghost.py" "$DIR" "$PROJ/include"

if [ "$WIN" = 1 ]; then
    # O EIM grava o "profile" de ativacao em C:\Espressif\tools
    ACT="${IDF_ACTIVATE:-/c/Espressif/tools/Microsoft.v6.1.PowerShell_profile.ps1}"
    [ -f "$ACT" ] || ACT=""
    [ -n "$ACT" ] || { echo "ERRO: script de ativacao do ESP-IDF v6.1 nao encontrado; defina IDF_ACTIVATE" >&2; exit 1; }
    env -u MSYSTEM powershell.exe -NoProfile -ExecutionPolicy Bypass -Command \
        "Remove-Item Env:MSYSTEM -ErrorAction SilentlyContinue; & '$(cygpath -w "$ACT")'; idf.py -C '$(cygpath -w "$DIR")' set-target esp32s3 build; exit \$LASTEXITCODE"
else
    (cd "$DIR" && idf.py set-target esp32s3 build)
fi

mkdir -p "$PROJ/firmwares/bin"
cp "$DIR/build/Ghost_ESP_IDF.bin" "$PROJ/firmwares/bin/ghost-cyberdeck.bin"
ls -l "$PROJ/firmwares/bin/ghost-cyberdeck.bin"
