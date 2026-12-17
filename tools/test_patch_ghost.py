"""Testes do firmwares/ghost/patch_ghost.py sobre uma arvore falsa com trechos do Ghost v2.2.2.

Rodar: cd tools && python -m unittest test_patch_ghost -v
"""
import os
import re
import shutil
import sys
import tempfile
import unittest

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(PROJ, "firmwares", "ghost"))
import patch_ghost  # noqa: E402

INCLUDE = os.path.join(PROJ, "include")

# Tela minima com o bloco do botao de sair (as outras 11 telas obrigatorias)
FAKE_VIEW = (
    "#if defined(CONFIG_USE_ENCODER) || defined(CONFIG_IS_ATOMS3R)\n"
    "    } else if (event->type == INPUT_TYPE_EXIT_BUTTON) {\n"
    "#endif\n"
)

# Trechos literais do Ghost v2.2.2 (commit 98d92efb), so o necessario para as ancoras.
FAKE = {
    "main/managers/views/options_screen.c": (
        "    } else if (event->type == INPUT_TYPE_JOYSTICK) {\n"
        "#if defined(CONFIG_USE_ENCODER) || defined(CONFIG_IS_ATOMS3R)\n"
        "    } else if (event->type == INPUT_TYPE_EXIT_BUTTON) {\n"
        "        back_event_cb(NULL);\n"
        "#endif\n"
        "#if defined(CONFIG_USE_ENCODER) || defined(CONFIG_IS_ATOMS3R)\n"
        "    encoder_only();\n"
        "#endif\n"
    ),
    "main/CMakeLists.txt": (
        'file(GLOB_RECURSE app_sources \n    "${CMAKE_SOURCE_DIR}/main/*.c"\n)\n'
        'list(FILTER app_sources EXCLUDE REGEX "managers/nfc/flipper_parsers/.*\\\\.c")\n'
        'list(FILTER app_sources EXCLUDE REGEX "vendor/ed25519/.*\\\\.c")\n'
    ),
    "main/main.c": (
        '#include "sdkconfig.h"\n#include "boot_banner_text.h"\n\n'
        "static void deferred_sd_init_task(void *arg) {\n"
        "    // only need enough time for splash_create to render the progress bar.\n"
        "    vTaskDelay(pdMS_TO_TICKS(200));\n"
        '    ESP_LOGI(TAG, "Deferred SD Card init starting");\n}\n\n'
        "void app_main(void) {\n#if defined(CONFIG_IDF_TARGET_ESP32)\n#endif\n}\n"
    ),
    "main/managers/display_manager.c": (
        '#include "managers/display_manager.h"\n#include "driver/gpio.h"\n\n'
        "void f(void) {\n    touch_driver_read(&touch_driver, &touch_data);\n"
        "    plugin_api_record_touch_state(touch_data.state == LV_INDEV_STATE_PR,\n"
        "                                  (int)touch_data.point.x, (int)touch_data.point.y);\n"
        "}\n"
        "#elif defined(CONFIG_USE_JOYSTICK)\n#ifdef CONFIG_USE_TDECK\n#endif\n"
    ),
    "main/managers/settings_manager.c": (
        "static bool settings_should_use_noop_dualcomm_pins(void) {\n"
        "#elif defined(CONFIG_BUILD_CONFIG_TEMPLATE)\n"
        '  return strcmp(CONFIG_BUILD_CONFIG_TEMPLATE, "Pancake") == 0 ||\n'
        '         strcmp(CONFIG_BUILD_CONFIG_TEMPLATE, "MarauderV8") == 0;\n'
        "#else\n  return false;\n#endif\n}\n"
    ),
    "include/managers/ota_manager.h": (
        "#ifndef OTA_MANAGER_H\n#define OTA_MANAGER_H\n"
        "#define GHOSTESP_OTA_SUPPORTED (CONFIG_ESPTOOLPY_FLASHSIZE_8MB || CONFIG_ESPTOOLPY_FLASHSIZE_16MB)\n"
        "#endif\n"
    ),
    "components/lvgl_esp32_drivers/lvgl_spi_conf.h": (
        "  #if defined(CONFIG_USE_ENCODER)\n    #define SPI_TFT_SPI_MODE (0)\n  #else\n"
        "    #define SPI_TFT_SPI_MODE (2)\n  #endif\n"
    ),
    "components/lvgl_esp32_drivers/lvgl_tft/st7789.c": (
        "        {ST7789_LCMCTRL, {0x2c}, 1},\n"
        "        {ST7789_LCMCTRL, {0x26}, 1},\n"
        "    uint8_t data[] =\n    {\n#if defined(CONFIG_CROWPANEL_ADVANCE_SMALL_SPI_LCD)\n"
        "    0x00, 0xC0, 0xA0, 0x60\n#elif CONFIG_LV_PREDEFINED_DISPLAY_TTGO\n"
        "\t0x60, 0xA0, 0x00, 0xC0\n#else\n\t0xC0, 0x00, 0x60, 0xA0\n#endif\n    };\n"
    ),
    "components/esp-idf-pn532/src/pn532_driver_i2c.c": (
        "void pn532_release_io(pn532_io_handle_t io_handle)\n{\n"
        "    if (driver_config->owns_i2c_bus && driver_config->bus_handle) {\n"
        "        esp_err_t r = i2c_del_master_bus(driver_config->bus_handle);\n"
        "        if (r != ESP_OK) {\n"
        "            ESP_LOGW(TAG, \"i2c_del_master_bus failed: 0x%x\", (int)r);\n"
        "        }\n"
        "        driver_config->bus_handle = NULL;\n"
        "        driver_config->owns_i2c_bus = false;\n"
        "    }\n"
        "}\n"
    ),
    "main/core/commands/cmd_portal.c": (
        "static void sinkhole_https_print_status(void) {\n"
        "    char last[SINKHOLE_HTTPS_MAX_HOST];\n"
        "    char clients[SINKHOLE_HTTPS_ACCEPTED_MAX * (SINKHOLE_HTTPS_MAX_HOST + 20)];\n"
        "    size_t len = sinkhole_https_accepted_clients(clients, sizeof(clients));\n"
        "    if (len > 0) {\n    }\n\n"
        "    char list[SINKHOLE_INTERCEPT_MAX * (SINKHOLE_MAX_DOMAIN + 1)];\n"
        "    len = dns_sinkhole_list_intercept(list, sizeof(list));\n"
        "}\n"
        "void handle_sinkhole_cmd(int argc, char **argv) {\n"
        "        if (strcmp(argv[2], \"list\") == 0) {\n"
        "            char list[SINKHOLE_INTERCEPT_MAX * (SINKHOLE_MAX_DOMAIN + 1)];\n"
        "            size_t len = dns_sinkhole_list_intercept(list, sizeof(list));\n"
        "            if (len == 0) {\n"
        "        }\n"
        "}\n"
    ),
}


def read(root, rel):
    with open(os.path.join(root, rel), encoding="utf-8", newline="") as f:
        return f.read()


def snapshot(root):
    return {rel: read(root, rel) for rel in FAKE}


for _nome in patch_ghost.VIEW_REQUIRED:
    FAKE.setdefault("main/managers/views/" + _nome, FAKE_VIEW)


class PatchGhostTest(unittest.TestCase):
    def setUp(self):
        self.root = tempfile.mkdtemp()
        for rel, text in FAKE.items():
            path = os.path.join(self.root, rel)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w", encoding="utf-8", newline="") as f:
                f.write(text)

    def tearDown(self):
        shutil.rmtree(self.root)

    def test_applies(self):
        patch_ghost.patch(self.root, INCLUDE)
        cdir = os.path.join(self.root, "main", "cyberdeck")
        for name in ("exit_logic.h", "launcher_exit.h", "joystick_logic.h", "cyberdeck_exit.h", "cyberdeck_exit.cpp"):
            self.assertTrue(os.path.isfile(os.path.join(cdir, name)), name)
        cmake = read(self.root, "main/CMakeLists.txt")
        self.assertIn('"${CMAKE_SOURCE_DIR}/main/cyberdeck/cyberdeck_exit.cpp"', cmake)
        # O main do Ghost passa -Wno-incompatible-pointer-types (so C) a todos os fontes;
        # com -Werror isso quebra o .cpp, entao so ele recebe -Wno-error.
        self.assertIn('PROPERTIES COMPILE_OPTIONS "-Wno-error"', cmake)
        # o ESP-IDF le o CMakeLists antes em modo script, onde esse comando nao existe
        self.assertIn("if(NOT CMAKE_BUILD_EARLY_EXPANSION)\n    set_source_files_properties(", cmake)
        main_c = read(self.root, "main/main.c")
        self.assertIn('#include "cyberdeck/cyberdeck_exit.h"', main_c)
        self.assertIn("void app_main(void) {\n    cyberdeck_exit_button_task_start();", main_c)
        self.assertNotIn("cyberdeck_touch_reset", main_c)  # o GPIO 2 agora e o T_CS do XPT2046
        disp = read(self.root, "main/managers/display_manager.c")
        self.assertIn('#include "../cyberdeck/cyberdeck_exit.h"', disp)
        self.assertIn(
            "(int)touch_data.point.x, (int)touch_data.point.y);\n"
            "    cyberdeck_exit_touch(touch_data.state == LV_INDEV_STATE_PR,",
            disp)

    def test_ghostlink_uart_parked(self):
        """O GhostLink usa UART TX 6 / RX 7 no S3: sao os CS do CC1101 e do NRF24 aqui."""
        patch_ghost.patch(self.root, INCLUDE)
        sm = read(self.root, "main/managers/settings_manager.c")
        self.assertIn('return strcmp(CONFIG_BUILD_CONFIG_TEMPLATE, "cyberdeck") == 0 ||\n'
                      '         strcmp(CONFIG_BUILD_CONFIG_TEMPLATE, "Pancake") == 0 ||', sm)

    def test_ota_disabled(self):
        patch_ghost.patch(self.root, INCLUDE)
        hdr = read(self.root, "include/managers/ota_manager.h")
        self.assertIn("#define GHOSTESP_OTA_SUPPORTED 0", hdr)
        self.assertNotIn("CONFIG_ESPTOOLPY_FLASHSIZE_16MB)", hdr)

    def test_sd_skipped_at_boot(self):
        """O SD nao e montado no boot: a tarefa pula logo apos o delay inicial."""
        patch_ghost.patch(self.root, INCLUDE)
        main_c = read(self.root, "main/main.c")
        skip = main_c.index('SD init skipped (Cyber-Deck')
        start = main_c.index('"Deferred SD Card init starting"')
        self.assertLess(skip, start)  # o skip vem antes do init real
        self.assertIn("boot_status_signal_completion();", main_c)
        self.assertIn("vTaskDelete(NULL);", main_c[skip:start])

    def test_st7789_bgr(self):
        """So a tabela generica (a do Cyber-Deck) ganha o bit BGR; indice 1 = 0x08, o em pe do launcher."""
        patch_ghost.patch(self.root, INCLUDE)
        src = read(self.root, "components/lvgl_esp32_drivers/lvgl_tft/st7789.c")
        self.assertIn("#else\n\t0xC8, 0x08, 0x68, 0xA8", src)
        self.assertIn("0x00, 0xC0, 0xA0, 0x60", src)
        self.assertIn("\t0x60, 0xA0, 0x00, 0xC0", src)

    def test_st7789_lcmctrl(self):
        """LCMCTRL 0x0C, como o launcher: o 0x26 do Ghost inverte a troca de eixos (XMV)."""
        patch_ghost.patch(self.root, INCLUDE)
        src = read(self.root, "components/lvgl_esp32_drivers/lvgl_tft/st7789.c")
        self.assertIn("{ST7789_LCMCTRL, {0x0C}, 1}", src)
        self.assertNotIn("{ST7789_LCMCTRL, {0x26}, 1}", src)
        self.assertIn("{ST7789_LCMCTRL, {0x2c}, 1}", src)  # tabela de outra placa

    def test_st7789_spi_mode(self):
        """SPI modo 3, como o TFT_eSPI do launcher usa no ST7789 (o Ghost usa o 2)."""
        patch_ghost.patch(self.root, INCLUDE)
        src = read(self.root, "components/lvgl_esp32_drivers/lvgl_spi_conf.h")
        self.assertIn("#define SPI_TFT_SPI_MODE (3)", src)
        self.assertNotIn("#define SPI_TFT_SPI_MODE (2)", src)

    def test_joystick_back(self):
        """RST do joystick (GPIO 4) apertado rapido = voltar: evento do botao de sair do Ghost."""
        patch_ghost.patch(self.root, INCLUDE)
        disp = read(self.root, "main/managers/display_manager.c")
        start = disp.index("#elif defined(CONFIG_USE_JOYSTICK)\n")
        body = disp[start:disp.index("#ifdef CONFIG_USE_TDECK", start)]
        self.assertIn("if (cyberdeck_back_take()) {", body)
        self.assertIn("INPUT_TYPE_EXIT_BUTTON", body)
        self.assertIn("set_backlight_brightness(100);", body)  # tela apagada: so acende

    def test_views_exit_button_with_joystick(self):
        """O voltar do RST (INPUT_TYPE_EXIT_BUTTON) vale nas telas com joystick, so nos blocos do botao."""
        patch_ghost.patch(self.root, INCLUDE)
        src = read(self.root, "main/managers/views/options_screen.c")
        self.assertIn("|| defined(CONFIG_USE_JOYSTICK) /* Cyber-Deck: RST = voltar */\n"
                      "    } else if (event->type == INPUT_TYPE_EXIT_BUTTON)", src)
        # o bloco que so e do encoder continua igual
        self.assertIn("#if defined(CONFIG_USE_ENCODER) || defined(CONFIG_IS_ATOMS3R)\n    encoder_only();", src)

    def test_views_all_required_patched(self):
        """Todas as telas da lista recebem o voltar; mudou uma, o patch falha (nao some calado)."""
        patch_ghost.patch(self.root, INCLUDE)
        for name in patch_ghost.VIEW_REQUIRED:
            self.assertIn("CONFIG_USE_JOYSTICK", read(self.root, "main/managers/views/" + name), name)
        path = os.path.join(self.root, "main", "managers", "views", "keyboard_screen.c")
        with open(path, "w", encoding="utf-8", newline="") as f:
            f.write("#if defined(CONFIG_USE_ENCODER)||defined(CONFIG_IS_ATOMS3R)\n")  # reformatado
        with self.assertRaises(SystemExit) as ctx:
            patch_ghost.patch(self.root, INCLUDE)
        self.assertIn("keyboard_screen.c", str(ctx.exception))

    def test_views_missing_anchor_fails(self):
        path = os.path.join(self.root, "main", "managers", "views", "options_screen.c")
        with open(path, "w", encoding="utf-8", newline="") as f:
            f.write("// sem o botao de sair\n")
        with self.assertRaises(SystemExit) as ctx:
            patch_ghost.patch(self.root, INCLUDE)
        self.assertIn("options_screen.c", str(ctx.exception))

    def test_sinkhole_buffers_off_the_serial_stack(self):
        # A SerialTask tem 8 KB de pilha; o "sinkhole status" usava ~11 KB e estourava por
        # cima do driver USB. Os buffers grandes vao para um buffer unico na PSRAM.
        patch_ghost.patch(self.root, INCLUDE)
        portal = read(self.root, "main/core/commands/cmd_portal.c")
        self.assertNotIn("char clients[", portal)
        self.assertNotIn("char list[", portal)
        self.assertIn("MALLOC_CAP_SPIRAM", portal)
        self.assertLess(portal.index("static char *cd_sinkhole_buf(void)"),
                        portal.index("static void sinkhole_https_print_status(void)"))
        self.assertEqual(portal.count("CD_SINKHOLE_BUF_SIZE);"), 3)
        self.assertNotIn("sizeof(clients)", portal)
        self.assertNotIn("sizeof(list)", portal)

    def test_nfc_solta_o_barramento_pelo_i2c_shared(self):
        """A 2a leitura de NFC falhava com "This is not master bus!" e pn532_init failed.

        O pn532_release_io chamava i2c_del_master_bus direto: o barramento sumia, mas o
        registro do i2c_shared (s_bus_handles[port]) continuava apontando para ele. O init
        seguinte via o registro cheio, devolvia esse ponteiro velho e o add_device recusava.
        So o corte de energia curava, porque zera o vetor estatico. Pelo i2c_shared_release_bus
        o registro e limpo junto com o barramento.
        """
        patch_ghost.patch(self.root, INCLUDE)
        drv = read(self.root, "components/esp-idf-pn532/src/pn532_driver_i2c.c")
        self.assertIn("i2c_shared_release_bus(driver_config->i2c_port_number)", drv)
        self.assertNotIn("i2c_del_master_bus(driver_config->bus_handle)", drv)

    def test_idempotent(self):
        patch_ghost.patch(self.root, INCLUDE)
        first = snapshot(self.root)
        patch_ghost.patch(self.root, INCLUDE)
        self.assertEqual(snapshot(self.root), first)

    def test_crlf_tree(self):
        """Checkout no Windows com core.autocrlf=true: arquivos com CRLF."""
        for rel, text in FAKE.items():
            with open(os.path.join(self.root, rel), "w", encoding="utf-8", newline="") as f:
                f.write(text.replace("\n", "\r\n"))
        patch_ghost.patch(self.root, INCLUDE)
        disp = read(self.root, "main/managers/display_manager.c")
        self.assertIn("    cyberdeck_exit_touch(touch_data.state == LV_INDEV_STATE_PR,\r\n", disp)
        self.assertNotIn("\n", disp.replace("\r\n", ""))  # nenhum LF solto
        self.assertIn("#define GHOSTESP_OTA_SUPPORTED 0", read(self.root, "include/managers/ota_manager.h"))

    def test_missing_anchor_fails(self):
        path = os.path.join(self.root, "main", "managers", "display_manager.c")
        with open(path, "w", encoding="utf-8", newline="") as f:
            f.write('#include "managers/display_manager.h"\n')  # sem a leitura do touch
        before = snapshot(self.root)
        with self.assertRaises(SystemExit) as ctx:
            patch_ghost.patch(self.root, INCLUDE)
        self.assertIn("display_manager.c", str(ctx.exception))
        self.assertEqual(snapshot(self.root), before)
        self.assertFalse(os.path.exists(os.path.join(self.root, "main", "cyberdeck")))


class BridgeSourceTest(unittest.TestCase):
    """A ponte roda em tasks do FreeRTOS (sem teste nativo): guarda as regras no fonte."""

    @classmethod
    def setUpClass(cls):
        with open(os.path.join(PROJ, "firmwares", "ghost", "cyberdeck_exit.cpp"), encoding="utf-8") as f:
            cls.src = f.read()

    def _body(self, name):
        start = self.src.index(name + "(")
        open_ = self.src.index("{", start)
        depth, i = 0, open_
        while True:
            depth += {"{": 1, "}": -1}.get(self.src[i], 0)
            if depth == 0:
                return self.src[open_:i + 1]
            i += 1

    def test_touch_path_does_not_reboot(self):
        # O touch roda na task RawInput do Ghost, com pilha na PSRAM: gravar o otadata
        # dali dispara o assert do cache (spi_flash) e reinicia no proprio Ghost.
        body = self._body('extern "C" void cyberdeck_exit_touch')
        self.assertNotIn("launcher_exit", body)
        self.assertIn("exit_hold_update", body)

    def test_button_task_reports_back(self):
        # toque rapido = voltar (decidido ao soltar, rst_tap_update), segurado = launcher
        body = self._body("static void cyberdeck_exit_button_task")
        self.assertIn("rst_tap_update(tap, pressed,", body)
        self.assertIn("s_back_requested = true", body)

    def test_button_task_reboots_with_enough_stack(self):
        self.assertIn("launcher_exit_reboot()", self._body("static void cyberdeck_exit_button_task"))
        m = re.search(r'xTaskCreate\(cyberdeck_exit_button_task, "cd_exit_btn", (\d+), nullptr, (\d+)', self.src)
        self.assertIsNotNone(m)
        self.assertGreaterEqual(int(m.group(1)), 4096)  # esp_ota_set_boot_partition + esp_restart
        self.assertGreaterEqual(int(m.group(2)), 5)


class BuildScriptTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(os.path.join(PROJ, "tools", "build_ghost.sh"), encoding="utf-8") as f:
            cls.sh = f.read()

    def test_stale_bridge_removed_before_patch(self):
        rm = self.sh.index('rm -rf "$DIR/main/cyberdeck"')
        # a invocacao do script (com caminho e aspas), nao a mencao num comentario
        self.assertLess(rm, self.sh.index('/patch_ghost.py"'))

    def test_fetch_only_when_commit_missing(self):
        self.assertIn('cat-file -e "$GHOST_COMMIT^{commit}"', self.sh)
        self.assertNotIn("fetch --depth 1", self.sh)


if __name__ == "__main__":
    unittest.main()
