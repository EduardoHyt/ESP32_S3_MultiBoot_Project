"""Aplica o "sair" e os ajustes da tela do Cyber-Deck, desliga o OTA e pula o SD no boot no Ghost ESP (v2.2.3-pre4; as ancoras sao as mesmas da v2.2.2).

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

# SD no boot: o SD divide o SPI com a tela e montar no boot congela o LVGL (confirmado por
# log na placa). O modulo de SD proprio ainda nao esta ligado. Pula a montagem no boot, igual
# ao skip do modo wireless da CrowPanel que ja existe no mesmo arquivo. Reavaliar quando o
# modulo de SD chegar (conferir o CS no GPIO 5).
SDSKIP_OLD = (
    "    // only need enough time for splash_create to render the progress bar.\n"
    "    vTaskDelay(pdMS_TO_TICKS(200));\n"
)
SDSKIP_NEW = SDSKIP_OLD + (
    "    /* Cyber-Deck: pula a montagem do SD no boot (SPI compartilhado com a tela\n"
    "     * congela o LVGL; modulo de SD proprio ainda nao ligado). */\n"
    "    ESP_LOGI(TAG, \"SD init skipped (Cyber-Deck: SPI compartilhado com a tela)\");\n"
    "#ifdef CONFIG_WITH_SCREEN\n"
    "    boot_status_set_progress(100.0f, \"SD desativado\");\n"
    "    boot_status_signal_completion();\n"
    "#endif\n"
    "    vTaskDelete(NULL);\n"
    "    return;\n"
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

# ST7789: a tela do Cyber-Deck usa ordem BGR (bit 3 do MADCTL), como o TFT_RGB_ORDER=0
# do launcher. A tabela generica do driver (retrato, retrato inv., paisagem, paisagem inv.)
# e RGB; so o bit de cor muda. O em pe do launcher (0x08) e o indice 1.
MADCTL_OLD = "#else\n\t0xC0, 0x00, 0x60, 0xA0\n#endif\n"
MADCTL_NEW = "#else\n\t0xC8, 0x08, 0x68, 0xA8  /* Cyber-Deck: BGR */\n#endif\n"

# ST7789: SPI modo 3, o mesmo do launcher (TFT_eSPI). No modo 2 do Ghost o dado muda na
# borda de subida, justamente a que o ST7789 usa para ler.
SPIMODE_OLD = "    #define SPI_TFT_SPI_MODE (2)\n"
SPIMODE_NEW = "    #define SPI_TFT_SPI_MODE (3)  /* Cyber-Deck: igual ao launcher */\n"

# ST7789: LCMCTRL (0xC0) igual ao do launcher. O 0x26 do Ghost liga o XMV, que inverte a
# troca de eixos do MADCTL (a imagem deitada saia em pe, com as linhas sobrepostas).
LCM_OLD = "        {ST7789_LCMCTRL, {0x26}, 1},\n"
LCM_NEW = "        {ST7789_LCMCTRL, {0x0C}, 1},  /* Cyber-Deck: igual ao launcher */\n"

# RST do joystick (GPIO 4) apertado rapido = voltar, pelo evento do botao de sair do Ghost
BACK_OLD = "#elif defined(CONFIG_USE_JOYSTICK)\n#ifdef CONFIG_USE_TDECK\n"
BACK_NEW = (
    "#elif defined(CONFIG_USE_JOYSTICK)\n"
    "    if (cyberdeck_back_take()) {  /* Cyber-Deck: RST do joystick = voltar */\n"
    "      last_touch_time = xTaskGetTickCount();\n"
    "      if (is_backlight_dimmed || is_backlight_off) {\n"
    "        set_backlight_brightness(100);\n"
    "        is_backlight_dimmed = false;\n"
    "        is_backlight_off = false;\n"
    "      } else {\n"
    "        InputEvent back_event = {0};\n"
    "        back_event.type = INPUT_TYPE_EXIT_BUTTON;\n"
    "        back_event.data.exit_pressed = true;\n"
    "        xQueueSend(input_queue, &back_event, pdMS_TO_TICKS(10));\n"
    "      }\n"
    "    }\n"
    "#ifdef CONFIG_USE_TDECK\n"
)

# Sinkhole: os comandos rodam na SerialTask, que tem 8 KB de pilha na RAM interna. O
# "sinkhole status" usava ~11 KB (handle_sinkhole_cmd 4,5 KB + print_status 6,6 KB, medidos
# no binario) e estourava por cima do driver USB-JTAG: o Ghost caia 30-80 s depois
# (assert no mutex ou lista do ringbuffer corrompida). Os buffers grandes (2,2 KB e 4,1 KB)
# passam para um buffer unico na PSRAM, criado no 1o uso. So a SerialTask usa (um comando
# por vez) e os dois usos do print_status sao em sequencia.
PORTAL = "main/core/commands/cmd_portal.c"
SINK_FN_OLD = "static void sinkhole_https_print_status(void) {\n"
SINK_FN_NEW = (
    "/* Cyber-Deck: buffer grande fora da pilha da SerialTask (8 KB), na PSRAM. */\n"
    "#define CD_SINKHOLE_BUF_SIZE (SINKHOLE_INTERCEPT_MAX * (SINKHOLE_MAX_DOMAIN + 1))\n"
    "_Static_assert(CD_SINKHOLE_BUF_SIZE >= SINKHOLE_HTTPS_ACCEPTED_MAX * (SINKHOLE_HTTPS_MAX_HOST + 20),\n"
    "               \"buffer do Cyber-Deck menor que a lista de clientes\");\n"
    "static char *cd_sinkhole_buf(void) {\n"
    "    static char *buf = NULL;\n"
    "    if (!buf) buf = heap_caps_malloc(CD_SINKHOLE_BUF_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);\n"
    "    if (!buf) glog(\"Sem memoria para o Sinkhole\\n\");\n"
    "    return buf;\n"
    "}\n\n"
) + SINK_FN_OLD
SINK_CLIENTS_OLD = (
    "    char clients[SINKHOLE_HTTPS_ACCEPTED_MAX * (SINKHOLE_HTTPS_MAX_HOST + 20)];\n"
    "    size_t len = sinkhole_https_accepted_clients(clients, sizeof(clients));\n"
)
SINK_CLIENTS_NEW = (
    "    char *clients = cd_sinkhole_buf(); /* Cyber-Deck: fora da pilha */\n"
    "    if (!clients) return;\n"
    "    size_t len = sinkhole_https_accepted_clients(clients, CD_SINKHOLE_BUF_SIZE);\n"
)
SINK_LIST_OLD = (
    "    char list[SINKHOLE_INTERCEPT_MAX * (SINKHOLE_MAX_DOMAIN + 1)];\n"
    "    len = dns_sinkhole_list_intercept(list, sizeof(list));\n"
)
SINK_LIST_NEW = (
    "    char *list = clients; /* Cyber-Deck: mesmo buffer, clientes ja impressos */\n"
    "    len = dns_sinkhole_list_intercept(list, CD_SINKHOLE_BUF_SIZE);\n"
)
SINK_ILIST_OLD = (
    "            char list[SINKHOLE_INTERCEPT_MAX * (SINKHOLE_MAX_DOMAIN + 1)];\n"
    "            size_t len = dns_sinkhole_list_intercept(list, sizeof(list));\n"
)
SINK_ILIST_NEW = (
    "            char *list = cd_sinkhole_buf(); /* Cyber-Deck: fora da pilha */\n"
    "            if (!list) return;\n"
    "            size_t len = dns_sinkhole_list_intercept(list, CD_SINKHOLE_BUF_SIZE);\n"
)

# A 2a leitura de NFC falhava sempre: "This is not master bus!" e pn532_init failed (so o
# corte de energia curava). O pn532_release_io apaga o barramento com i2c_del_master_bus
# direto, mas o registro do i2c_shared (s_bus_handles[port]) fica apontando para ele; o
# init seguinte ve o registro cheio e devolve esse ponteiro velho, que o add_device recusa.
# O i2c_shared_release_bus apaga o barramento e limpa o registro junto.
PN532_DRV = "components/esp-idf-pn532/src/pn532_driver_i2c.c"
PN532_BUS_OLD = (
    "        esp_err_t r = i2c_del_master_bus(driver_config->bus_handle);\n"
    "        if (r != ESP_OK) {\n"
    '            ESP_LOGW(TAG, "i2c_del_master_bus failed: 0x%x", (int)r);\n'
    "        }\n"
)
PN532_BUS_NEW = (
    "        /* Cyber-Deck: pelo i2c_shared, que limpa o registro do barramento junto. */\n"
    "        esp_err_t r = i2c_shared_release_bus(driver_config->i2c_port_number);\n"
    "        if (r != ESP_OK) {\n"
    '            ESP_LOGW(TAG, "i2c_shared_release_bus failed: 0x%x", (int)r);\n'
    "        }\n"
)

EDITS = [
    (PN532_DRV, PN532_BUS_OLD, PN532_BUS_NEW),
    (PORTAL, SINK_FN_OLD, SINK_FN_NEW),
    (PORTAL, SINK_CLIENTS_OLD, SINK_CLIENTS_NEW),
    (PORTAL, SINK_LIST_OLD, SINK_LIST_NEW),
    (PORTAL, SINK_ILIST_OLD, SINK_ILIST_NEW),
    ("main/managers/settings_manager.c", COMM_OLD, COMM_NEW),
    ("main/CMakeLists.txt", CMAKE_OLD, CMAKE_NEW),
    ("main/main.c", MAIN_INC_OLD, MAIN_INC_NEW),
    ("main/main.c", MAIN_OLD, MAIN_NEW),
    ("main/main.c", SDSKIP_OLD, SDSKIP_NEW),
    ("main/managers/display_manager.c", DISP_INC_OLD, DISP_INC_NEW),
    ("main/managers/display_manager.c", TOUCH_OLD, TOUCH_NEW),
    ("main/managers/display_manager.c", BACK_OLD, BACK_NEW),
    ("include/managers/ota_manager.h", OTA_OLD, OTA_NEW),
    ("components/lvgl_esp32_drivers/lvgl_tft/st7789.c", MADCTL_OLD, MADCTL_NEW),
    ("components/lvgl_esp32_drivers/lvgl_tft/st7789.c", LCM_OLD, LCM_NEW),
    ("components/lvgl_esp32_drivers/lvgl_spi_conf.h", SPIMODE_OLD, SPIMODE_NEW),
]

# Telas que so tratam o botao de sair (INPUT_TYPE_EXIT_BUTTON) em placas com encoder:
# no Cyber-Deck o RST do joystick manda esse evento, entao ele precisa valer tambem com
# CONFIG_USE_JOYSTICK (senao o voltar chega e e ignorado: opcoes, menu, teclado, NFC...).
# So troca a condicao quando a linha seguinte e o tratamento do evento de sair.
VIEWS_DIR = "main/managers/views"
VIEW_GUARD_OLD = "#if defined(CONFIG_USE_ENCODER) || defined(CONFIG_IS_ATOMS3R)"
VIEW_GUARD_NEW = (
    "#if defined(CONFIG_USE_ENCODER) || defined(CONFIG_IS_ATOMS3R) || defined(CONFIG_USE_JOYSTICK)"
    " /* Cyber-Deck: RST = voltar */"
)
# Telas que precisam do voltar (Ghost v2.2.3-pre4). Todas sao obrigatorias: se o Ghost mudar
# o "#if" de uma delas, o patch falha em vez de deixar o voltar sumir so naquela tela.
VIEW_REQUIRED = [
    "app_gallery_screen.c", "badble_view.c", "badusb_view.c", "cloud_store_screen.c",
    "keyboard_screen.c", "lora_view.c", "main_menu_screen.c", "nfc_view.c",
    "nrf24_analyzer_view.c", "number_pad_screen.c", "options_screen.c", "sd_browser_screen.c",
]


def _patch_view(text):
    """(texto, quantas condicoes trocadas) com o joystick incluido no botao de sair."""
    nl = "\r\n" if "\r\n" in text else "\n"
    lines = text.split(nl)
    n = 0
    for i in range(len(lines) - 1):
        if lines[i].strip() == VIEW_GUARD_OLD and "INPUT_TYPE_EXIT_BUTTON" in lines[i + 1]:
            lines[i] = lines[i].replace(VIEW_GUARD_OLD, VIEW_GUARD_NEW)
            n += 1
    return nl.join(lines), n


BRIDGE = ["cyberdeck_exit.h", "cyberdeck_exit.cpp"]
HEADERS = ["exit_logic.h", "launcher_exit.h", "screen_layout.h", "joystick_logic.h"]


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
    views = os.path.join(src_dir, VIEWS_DIR)
    for name in VIEW_REQUIRED:
        if not os.path.isfile(os.path.join(views, name)):
            raise SystemExit(f"patch_ghost: arquivo nao encontrado: {VIEWS_DIR}/{name}")
    for name in sorted(os.listdir(views)):
        if not name.endswith(".c"):
            continue
        rel = f"{VIEWS_DIR}/{name}"
        text = texts.get(rel) or _read(os.path.join(src_dir, rel))
        new, n = _patch_view(text)
        if name in VIEW_REQUIRED and n == 0 and VIEW_GUARD_NEW not in text:
            raise SystemExit(f"patch_ghost: ancora nao encontrada em {rel}: {VIEW_GUARD_OLD!r}")
        if n:
            texts[rel] = new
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
    print("patch_ghost: ok (sair, voltar pelo RST, OTA desligado, cores BGR, SD fora do boot,"
          " Sinkhole fora da pilha, barramento do NFC solto pelo i2c_shared)")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    patch(sys.argv[1], sys.argv[2])
