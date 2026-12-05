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

# Trechos literais do Ghost v2.2.2 (commit 98d92efb), so o necessario para as ancoras.
FAKE = {
    "main/CMakeLists.txt": (
        'file(GLOB_RECURSE app_sources \n    "${CMAKE_SOURCE_DIR}/main/*.c"\n)\n'
        'list(FILTER app_sources EXCLUDE REGEX "managers/nfc/flipper_parsers/.*\\\\.c")\n'
        'list(FILTER app_sources EXCLUDE REGEX "vendor/ed25519/.*\\\\.c")\n'
    ),
    "main/main.c": (
        '#include "sdkconfig.h"\n#include "boot_banner_text.h"\n\n'
        "void app_main(void) {\n#if defined(CONFIG_IDF_TARGET_ESP32)\n#endif\n}\n"
    ),
    "main/managers/display_manager.c": (
        '#include "managers/display_manager.h"\n#include "driver/gpio.h"\n\n'
        "void f(void) {\n    touch_driver_read(&touch_driver, &touch_data);\n"
        "    plugin_api_record_touch_state(touch_data.state == LV_INDEV_STATE_PR,\n"
        "                                  (int)touch_data.point.x, (int)touch_data.point.y);\n"
        "}\n"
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
}


def read(root, rel):
    with open(os.path.join(root, rel), encoding="utf-8", newline="") as f:
        return f.read()


def snapshot(root):
    return {rel: read(root, rel) for rel in FAKE}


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
        for name in ("exit_logic.h", "launcher_exit.h", "cyberdeck_exit.h", "cyberdeck_exit.cpp"):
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
        # o Ghost nao aciona o RST do FT6336: o pulso vem logo depois, antes do init da tela
        self.assertRegex(main_c, r"cyberdeck_exit_button_task_start\(\);[^\n]*\n    cyberdeck_touch_reset\(\);")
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

    def test_button_task_reboots_with_enough_stack(self):
        self.assertIn("launcher_exit_reboot()", self._body("static void cyberdeck_exit_button_task"))
        m = re.search(r'xTaskCreate\(cyberdeck_exit_button_task, "cd_exit_btn", (\d+), nullptr, (\d+)', self.src)
        self.assertIsNotNone(m)
        self.assertGreaterEqual(int(m.group(1)), 4096)  # esp_ota_set_boot_partition + esp_restart
        self.assertGreaterEqual(int(m.group(2)), 5)


class TouchResetSourceTest(unittest.TestCase):
    """O pulso de RST do touch usa o mesmo pino do launcher e termina em nivel alto."""

    def test_touch_reset_pulses_rst_pin(self):
        with open(os.path.join(PROJ, "firmwares", "ghost", "cyberdeck_exit.cpp"), encoding="utf-8") as f:
            src = f.read()
        with open(os.path.join(PROJ, "include", "pinout_config.h"), encoding="utf-8") as f:
            rst = int(re.search(r"#define PIN_TOUCH_RST\s+(\d+)", f.read()).group(1))
        m = re.search(r"#define CYBERDECK_TOUCH_RST_PIN\s+(\d+)", src)
        self.assertIsNotNone(m)
        self.assertEqual(int(m.group(1)), rst)
        start = src.index('extern "C" void cyberdeck_touch_reset(void)')
        body = src[start:src.index("\n}\n", start)]
        low = body.index("gpio_set_level((gpio_num_t)CYBERDECK_TOUCH_RST_PIN, 0)")
        high = body.index("gpio_set_level((gpio_num_t)CYBERDECK_TOUCH_RST_PIN, 1)")
        self.assertLess(low, high)


class BuildScriptTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(os.path.join(PROJ, "tools", "build_ghost.sh"), encoding="utf-8") as f:
            cls.sh = f.read()

    def test_stale_bridge_removed_before_patch(self):
        rm = self.sh.index('rm -rf "$DIR/main/cyberdeck"')
        self.assertLess(rm, self.sh.index("patch_ghost.py"))

    def test_fetch_only_when_commit_missing(self):
        self.assertIn('cat-file -e "$GHOST_COMMIT^{commit}"', self.sh)
        self.assertNotIn("fetch --depth 1", self.sh)


if __name__ == "__main__":
    unittest.main()
