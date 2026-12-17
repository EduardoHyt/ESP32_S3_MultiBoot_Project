#!/bin/bash
# Confere os patches contra o codigo real dos firmwares, nos commits fixados dos build_*.sh:
# cada patch tem que aplicar, e aplicar de novo sem mudar nada. Nao compila nada (~1 min).
# Uso: tools/conferir_patches.sh [pasta_de_trabalho]   (padrao: uma pasta temporaria)
set -euo pipefail

PROJ="$(cd "$(dirname "$0")/.." && pwd)"
WORK="${1:-$(mktemp -d)}"
PY="${PY:-python3}"

# Valor de uma variavel (NOME=valor) de um build_*.sh: os scripts sao a unica fonte
valor() { sed -n "s/^$2=\([^ ]*\).*/\1/p" "$PROJ/tools/$1" | head -n 1; }

# Clona (sem os arquivos, que vem sob demanda) e deixa no commit fixado, sem patch
baixar() {
    local dir="$WORK/$1" repo="$2" commit="$3"
    [ -n "$repo" ] && [ -n "$commit" ] || { echo "ERRO: repositorio ou commit do $1 nao encontrado no build_$1.sh" >&2; exit 1; }
    if [ ! -d "$dir/.git" ]; then
        git clone -q --filter=blob:none --no-checkout "$repo" "$dir"
    fi
    git -C "$dir" cat-file -e "$commit^{commit}" 2>/dev/null || git -C "$dir" fetch -q origin "$commit"
    git -C "$dir" checkout -q -f "$commit"
    git -C "$dir" clean -q -fd
}

# Roda o patch duas vezes: a 2a nao pode mudar nenhum arquivo
conferir() {
    local nome="$1" dir="$WORK/$1"
    shift
    "$PY" "$@"
    local antes depois
    antes="$(git -C "$dir" diff | sha256sum)"
    [ -n "$(git -C "$dir" status --porcelain)" ] || { echo "ERRO: o patch do $nome nao mudou nada" >&2; exit 1; }
    "$PY" "$@"
    depois="$(git -C "$dir" diff | sha256sum)"
    [ "$antes" = "$depois" ] || { echo "ERRO: o patch do $nome muda o codigo na 2a aplicacao" >&2; exit 1; }
    echo "ok: $nome"
}

baixar bruce "$(valor build_bruce.sh BRUCE_REPO)" "$(valor build_bruce.sh BRUCE_COMMIT)"
conferir bruce "$PROJ/firmwares/bruce/patch_bruce.py" "$WORK/bruce"

baixar marauder "$(valor build_marauder.sh MARAUDER_REPO)" "$(valor build_marauder.sh MARAUDER_COMMIT)"
conferir marauder "$PROJ/firmwares/marauder/patch_marauder.py" "$WORK/marauder" "$PROJ/include"

baixar ghost "$(valor build_ghost.sh GHOST_REPO)" "$(valor build_ghost.sh GHOST_COMMIT)"
conferir ghost "$PROJ/firmwares/ghost/patch_ghost.py" "$WORK/ghost" "$PROJ/include"

# Pinos do Ghost sobre a configuracao real (este teste e pulado sem o clone)
(cd "$PROJ/tools" && GHOST_DIR="$WORK/ghost" "$PY" -m unittest test_ghost_config)
