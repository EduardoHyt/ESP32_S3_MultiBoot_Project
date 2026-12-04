"""Aplica o "sair" do Cyber-Deck e desliga o OTA no Ghost ESP v2.2.2.

Uso: python patch_ghost.py <pasta_do_ghost> <include_do_projeto>

Idempotente: rodar de novo nao muda nada. Confere todas as ancoras antes de
escrever; se faltar alguma (outra versao do Ghost), para com erro e nao altera nada.
"""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))

# Fonte nova (.cpp) fora do glob "main/*.c" do Ghost
CMAKE_OLD = 'list(FILTER app_sources EXCLUDE REGEX "managers/nfc/flipper_parsers/.*\\\\.c")\n'
CMAKE_NEW = CMAKE_OLD + (
    '# Cyber-Deck: "sair" para o launcher\n'
    'list(APPEND app_sources "${CMAKE_SOURCE_DIR}/main/cyberdeck/cyberdeck_exit.cpp")\n'
    '# o main passa -Wno-incompatible-pointer-types (so C) a todos os fontes; com -Werror\n'
    '# isso vira erro no C++. (Na leitura previa em modo script o comando nao existe.)\n'
    'if(NOT CMAKE_BUILD_EARLY_EXPANSION)\n'
    '    set_source_files_properties("${CMAKE_SOURCE_DIR}/main/cyberdeck/cyberdeck_exit.cpp"\n'
    '        PROPERTIES COMPILE_OPTIONS "-Wno-error")\n'
    'endif()\n'
)

# Botao GPIO 4: logo no inicio do app_main, para funcionar mesmo se a tela travar
MAIN_INC_OLD = '#include "sdkconfig.h"\n'
MAIN_INC_NEW = MAIN_INC_OLD + '#include "cyberdeck/cyberdeck_exit.h"\n'
MAIN_OLD = "void app_main(void) {\n"
MAIN_NEW = MAIN_OLD + (
    "    cyberdeck_exit_button_task_start();  /* Cyber-Deck: GPIO 4 volta ao launcher */\n"
    "    cyberdeck_touch_reset();  /* Cyber-Deck: pulso no RST do FT6336 antes do init da tela */\n"
)

# Toque longo no canto: depois da leitura do touch (coordenadas ja rotacionadas)
DISP_INC_OLD = '#include "managers/display_manager.h"\n'
DISP_INC_NEW = DISP_INC_OLD + '#include "../cyberdeck/cyberdeck_exit.h"\n'
TOUCH_OLD = (
    "    plugin_api_record_touch_state(touch_data.state == LV_INDEV_STATE_PR,\n"
    "                                  (int)touch_data.point.x, (int)touch_data.point.y);\n"
)
TOUCH_NEW = TOUCH_OLD + (
    "    cyberdeck_exit_touch(touch_data.state == LV_INDEV_STATE_PR,\n"
    "                         (uint16_t)touch_data.point.x, (uint16_t)touch_data.point.y);\n"
)

# OTA: o Ghost ja compila stubs (ota/self_ota/peer_ota) quando a macro e 0.
# No multi-boot a "proxima particao OTA" seria o app3 (Marauder).
OTA_OLD = "#define GHOSTESP_OTA_SUPPORTED (CONFIG_ESPTOOLPY_FLASHSIZE_8MB || CONFIG_ESPTOOLPY_FLASHSIZE_16MB)\n"
OTA_NEW = "#define GHOSTESP_OTA_SUPPORTED 0  /* Cyber-Deck: OTA desligado (gravaria no app3/Marauder) */\n"

# GhostLink: no S3 a UART vai para TX 6 / RX 7, que aqui sao os CS do CC1101 e do NRF24.
# Na lista do proprio Ghost, as placas "estacionadas" ficam com os pinos em -1 (vale tambem
# para valores ja salvos na NVS).
COMM_OLD = (
    "#elif defined(CONFIG_BUILD_CONFIG_TEMPLATE)\n"
    '  return strcmp(CONFIG_BUILD_CONFIG_TEMPLATE, "Pancake") == 0 ||\n'
)
COMM_NEW = (
    "#elif defined(CONFIG_BUILD_CONFIG_TEMPLATE)\n"
    '  return strcmp(CONFIG_BUILD_CONFIG_TEMPLATE, "cyberdeck") == 0 ||\n'
    '         strcmp(CONFIG_BUILD_CONFIG_TEMPLATE, "Pancake") == 0 ||\n'
)

EDITS = [
    ("main/managers/settings_manager.c", COMM_OLD, COMM_NEW),
    ("main/CMakeLists.txt", CMAKE_OLD, CMAKE_NEW),
    ("main/main.c", MAIN_INC_OLD, MAIN_INC_NEW),
    ("main/main.c", MAIN_OLD, MAIN_NEW),
    ("main/managers/display_manager.c", DISP_INC_OLD, DISP_INC_NEW),
    ("main/managers/display_manager.c", TOUCH_OLD, TOUCH_NEW),
    ("include/managers/ota_manager.h", OTA_OLD, OTA_NEW),
]

BRIDGE = ["cyberdeck_exit.h", "cyberdeck_exit.cpp"]
HEADERS = ["exit_logic.h", "launcher_exit.h"]


def _read(path):
    with open(path, encoding="utf-8", newline="") as f:
        return f.read()


def _apply(text, old, new):
    """Texto com a edicao aplicada, ou None se a ancora nao existe.
    Respeita CRLF (checkout no Windows com core.autocrlf=true)."""
    if "\r\n" in text:
        old = old.replace("\n", "\r\n")
        new = new.replace("\n", "\r\n")
    if new in text:
        return text
    if text.count(old) != 1:
        return None
    return text.replace(old, new)


def patch(src_dir, include_dir):
    # 1. Calcula tudo em memoria; qualquer ancora faltando aborta sem escrever
    texts = {}
    for rel, old, new in EDITS:
        path = os.path.join(src_dir, rel)
        if rel not in texts:
            if not os.path.isfile(path):
                raise SystemExit(f"patch_ghost: arquivo nao encontrado: {rel}")
            texts[rel] = _read(path)
        result = _apply(texts[rel], old, new)
        if result is None:
            first = old.strip().splitlines()[0]
            raise SystemExit(f"patch_ghost: ancora nao encontrada em {rel}: {first!r}")
        texts[rel] = result
    for name in HEADERS:
        if not os.path.isfile(os.path.join(include_dir, name)):
            raise SystemExit(f"patch_ghost: {name} nao encontrado em {include_dir}")

    # 2. Copia a ponte e os headers do "sair" para main/cyberdeck/
    dest = os.path.join(src_dir, "main", "cyberdeck")
    os.makedirs(dest, exist_ok=True)
    for name in BRIDGE:
        shutil.copyfile(os.path.join(HERE, name), os.path.join(dest, name))
    for name in HEADERS:
        shutil.copyfile(os.path.join(include_dir, name), os.path.join(dest, name))

    # 3. Grava so o que mudou
    for rel, text in texts.items():
        path = os.path.join(src_dir, rel)
        if _read(path) != text:
            with open(path, "w", encoding="utf-8", newline="") as f:
                f.write(text)
    print("patch_ghost: ok (sair + OTA desligado)")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    patch(sys.argv[1], sys.argv[2])
