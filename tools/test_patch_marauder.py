"""Testes do firmwares/marauder/patch_marauder.py sobre uma arvore falsa com trechos do Marauder v1.21.0.

Rodar: cd tools && python -m unittest test_patch_marauder -v
"""
import io
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(PROJ, "firmwares", "marauder"))
import patch_marauder as pm  # noqa: E402

INCLUDE = os.path.join(PROJ, "include")

# Trechos literais do SDInterface.cpp no Marauder v1.21.0 (commit d9197cf).
SD_FAKE = (
    '#include "SDInterface.h"\n\n'
    "bool SDInterface::initSD() {\n"
    "    #elif defined(HAS_C5_SD)\n      if (!SD.begin(SD_CS, *_spi)) {\n"
    "    #else\n      if (!SD.begin(SD_CS)) {\n    #endif\n  }\n}\n\n"
    "void SDInterface::runUpdate(String file_name) {\n"
    '  if (file_name == "")\n'
    '    file_name = "/update.bin";\n\n'
    "  File updateBin = SD.open(file_name);\n"
    "  if (Update.begin(updateBin.size())) {}\n"
    "}\n"
)

FAKE = {
    "configs.h": "#ifndef configs_h\n  //// END BOARD TARGETS\n#endif\n",
    "Display.cpp": (
        '#include "Display.h"\n#include "BootSplashBitmap.h"\n\n'
        "uint8_t Display::updateTouch(uint16_t *x, uint16_t *y, uint16_t threshold) {\n"
        "      #elif !defined(HAS_CYD_TOUCH)\n" + pm.TOUCH_OLD + "      #endif\n}\n"
        "void Display::setCalData(bool landscape) {\n    if (!landscape) {\n"
        + pm.CAL_PORTRAIT_OLD + "\n      #elif defined(TFT_DIY)\n      #endif\n    }\n    else {\n"
        + pm.CAL_LANDSCAPE_OLD + "\n      #endif\n    }\n}\n"
    ),
    "esp32_marauder.ino": pm.INO_INCLUDE_OLD + "\n" + pm.INO_LOOP_OLD + "\n}\n",
    "SDInterface.cpp": SD_FAKE,
    "settings.cpp": "bool Settings::begin() {\n" + pm.SPIFFS_OLD + "    return false;\n  }\n}\n",
    "WiFiScan.cpp": (
        "#include \"WiFiScan.h\"\n\n"
        "void WiFiScan::executeBLESpam(EBLEPayloadType type) {\n  #ifdef HAS_BT\n"
        "    uint32_t now_time = millis();\n"
        "    NimBLEDevice::init(\"\");\n    NimBLEDevice::deinit();\n  #endif\n}\n"
    ),
    "MenuFunctions.cpp": (
        pm.MENU_INC_OLD + "\nvoid MenuFunctions::main(uint32_t currentTime)\n{\n"
        + pm.MENU_BACK_OLD + "\n  boolean pressed = false;\n}\n"
    ),
}


class TestPatchMarauder(unittest.TestCase):
    def setUp(self):
        self.root = tempfile.mkdtemp()
        self.sketch = os.path.join(self.root, "esp32_marauder")
        os.makedirs(self.sketch)
        for name, text in FAKE.items():
            with io.open(os.path.join(self.sketch, name), "w", encoding="utf-8", newline="\n") as f:
                f.write(text)

    def tearDown(self):
        shutil.rmtree(self.root)

    def run_patch(self):
        subprocess.run([sys.executable, os.path.join(PROJ, "firmwares", "marauder", "patch_marauder.py"),
                        self.root, INCLUDE], check=True, capture_output=True)

    def read(self, name):
        return io.open(os.path.join(self.sketch, name), encoding="utf-8").read()

    def test_update_do_sd_desligado(self):
        self.run_patch()
        s = self.read("SDInterface.cpp")
        corpo = s.split("void SDInterface::runUpdate(String file_name) {", 1)[1]
        guarda = corpo.index("#ifdef MARAUDER_CYBERDECK")
        self.assertLess(guarda, corpo.index("SD.open"))   # antes de abrir o arquivo
        self.assertLess(corpo.index("return;"), corpo.index("Update.begin"))
        self.assertIn("app4", s)                         # o comentario explica o motivo

    def test_touch_xpt2046_com_calibracao_do_launcher(self):
        self.run_patch()
        d = self.read("Display.cpp")
        self.assertIn('#include "cyberdeck_exit.h"', d)
        # XPT_CAL_* do launcher (142..3805 / 206..3781, eixos trocados) em retrato e paisagem
        self.assertEqual(pm.touch_cal(INCLUDE), ((206, 3575, 142, 3663, 2), (142, 3663, 206, 3575, 1)))
        self.assertIn("uint16_t calData[5] = { 206, 3575, 142, 3663, 2 };", d)
        self.assertIn("uint16_t calData[5] = { 142, 3663, 206, 3575, 1 };", d)
        # a opcao do Cyber-Deck vem antes da TFT_DIY que a Guition define
        self.assertLess(d.index("{ 206, 3575"), d.index("defined(TFT_DIY)"))
        self.assertEqual(d.count("#elif defined(TFT_SHIELD)"), 2)

    def test_sair_na_leitura_do_touch(self):
        self.run_patch()
        d = self.read("Display.cpp")
        corpo = d.split("#ifdef MARAUDER_CYBERDECK", 1)[1].split("#else", 1)[0]
        self.assertIn("CYBERDECK_EXIT_BUTTON();", corpo)
        self.assertIn("launcher_exit_hold_wh(touched != 0, *x, *y, millis(), "
                      "this->tft.width(), this->tft.height());", corpo)
        self.assertIn("return touched;", corpo)

    def test_joystick(self):
        self.run_patch()
        d = self.read("Display.cpp")
        corpo = d.split("#ifdef MARAUDER_CYBERDECK", 1)[1].split("#else", 1)[0]
        # o joystick so entra depois do "sair" por toque e quando o dedo nao toca
        self.assertLess(corpo.index("launcher_exit_hold_wh"), corpo.index("cyberdeck_joy_touch"))
        self.assertIn("if (!touched && cyberdeck_joy_touch(x, y)) touched = 1;", corpo)
        m = self.read("MenuFunctions.cpp")
        self.assertIn('#include "cyberdeck_exit.h"', m)
        self.assertLess(m.index("updateMenuMarquee"), m.index("cyberdeck_joy_back()"))
        self.assertLess(m.index("cyberdeck_joy_back()"), m.index("boolean pressed"))
        self.assertIn("this->changeMenu(current_menu->parentMenu, true);", m)
        self.assertTrue(os.path.exists(os.path.join(self.sketch, "joystick_logic.h")))

    def test_joystick_nos_pinos_do_launcher(self):
        import re
        def pins(path, prefix):
            with io.open(path, encoding="utf-8") as f:
                return {k[len(prefix):]: int(v) for k, v in
                        re.findall(r"#define (" + prefix + r"\w+)\s+(\d+)", f.read())}
        self.assertEqual(pins(os.path.join(PROJ, "firmwares", "marauder", "cyberdeck_exit.h"), "CD_JOY_"),
                         pins(os.path.join(INCLUDE, "pinout_config.h"), "PIN_JOY_"))

    def test_sd_no_spi_da_tela(self):
        self.run_patch()
        s = self.read("SDInterface.cpp")
        cd = s.index("#elif defined(MARAUDER_CYBERDECK)")
        self.assertLess(s.index("defined(HAS_C5_SD)"), cd)
        self.assertLess(cd, s.index("if (!SD.begin(SD_CS)) {"))
        self.assertIn("if (!SD.begin(SD_CS, TFT_eSPI::getSPIinstance())) {", s)

    def test_setup_da_tela(self):
        with io.open(os.path.join(PROJ, "firmwares", "marauder", "User_Setup_cyberdeck.h"),
                     encoding="utf-8") as f:
            u = f.read()
        for linha in ("#define ST7789_DRIVER", "#define TFT_INVERSION_OFF",
                      "#define TFT_RGB_ORDER TFT_BGR", "#define TOUCH_CS 2"):
            self.assertIn(linha, u)
        self.assertNotIn("ILI9341_DRIVER", u)

    def test_ble_spam_sem_init_deinit_por_pacote(self):
        self.run_patch()
        s = self.read("WiFiScan.cpp")
        i = s.index("#ifdef MARAUDER_CYBERDECK")
        j = s.index("return;", i)
        bloco = s[i:j]
        self.assertIn("NimBLEDevice::setOwnAddr(cdMac);", bloco)
        self.assertIn("cdMac[5] |= 0xC0;", bloco)  # aleatorio estatico
        self.assertNotIn("NimBLEDevice::deinit", bloco)  # sem deinit por pacote no caminho do Cyber-Deck
        self.assertIn("this->GetUniversalAdvertisementData(type)", bloco)

    def test_spiffs_na_particao_propria(self):
        self.run_patch()
        s = self.read("settings.cpp")
        novo = s.index('SPIFFS.begin(FORMAT_SPIFFS_IF_FAILED, "/spiffs", 10, "marauder")')
        self.assertLess(novo, s.index("#else"))
        self.assertLess(s.index("#else"), s.index("if (!SPIFFS.begin(FORMAT_SPIFFS_IF_FAILED)) {"))

    def test_reinicio_volta_ao_launcher(self):
        self.run_patch()
        linha = 'extern "C" bool verifyRollbackLater() { return true; }'
        self.assertEqual(self.read("esp32_marauder.ino").count(linha), 1)
        with io.open(os.path.join(PROJ, "firmwares", "marauder", "cyberdeck_exit.h"), encoding="utf-8") as f:
            self.assertNotIn("verifyRollbackLater", f.read())

    def test_idempotente(self):
        self.run_patch()
        primeiro = {n: self.read(n) for n in FAKE}
        self.run_patch()
        for n in FAKE:
            self.assertEqual(primeiro[n], self.read(n), n)

    def test_trecho_ausente_falha(self):
        with io.open(os.path.join(self.sketch, "SDInterface.cpp"), "w", encoding="utf-8") as f:
            f.write("// sem runUpdate\n")
        with self.assertRaises(subprocess.CalledProcessError):
            self.run_patch()


if __name__ == "__main__":
    unittest.main()
