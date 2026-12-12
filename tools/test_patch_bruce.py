"""Testes do patch_bruce.py (ajustes no codigo do Bruce)."""
import os
import shutil
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "firmwares", "bruce"))
import patch_bruce  # noqa: E402

RADIO_MEM = (
    "#include <esp_heap_caps.h>\n"
    "#include <stddef.h>\n"
    "#include <WiFi.h>\n"
    "static inline bool radioHasMemForBle() {\n"
    "    // return true; // uncomment to disable it\n"
    "    if (radioLargestDmaBlock() >= RADIO_BLE_MIN_DMA_BLOCK) return true;\n"
    "    Serial.printf(\"[RAM] Still only %d bytes DMA block, minimum %d needed\\n\",\n"
    "                  radioLargestDmaBlock(), RADIO_BLE_MIN_DMA_BLOCK);\n"
    "    return false;\n"
    "}\n"
)
BLE_SPAM = (
    "static void bleSpamDeinitAdvertiser() {\n"
    "    NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_PUBLIC);\n"
    "    // FIX: Always deinit - self-contained module\n"
    "    BLEDevice::deinit();\n"
    "}\n"
    "static void outra() {\n"
    "    BLEDevice::deinit();\n"
    "}\n"
)
KEYBOARD = (
    "#include \"mykeyboard.h\"\n"
    "template <int KeyboardHeight, int KeyboardWidth>\n"
    "String generalKeyboard(\n"
    "    String current_text, int max_size, String textbox_title, char keys[KeyboardHeight][KeyboardWidth][2],\n"
    "    bool mask_input = false\n"
    ") {\n"
    "    max_FM_size = tftWidth / (LW * FM) - 1;\n"
    "    resetTftDisplay();\n"
    "    touchPoint.Clear();\n"
    "\n"
    "    /* SUPPORT VARIABLES */\n"
    "    bool caps = false;\n"
    "}\n"
)


class PatchBruceTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        os.makedirs(os.path.join(self.dir, "src", "core"))
        self.path = os.path.join(self.dir, "src", "core", "radio_mem.h")
        with open(self.path, "w", encoding="utf-8", newline="\r\n") as f:
            f.write(RADIO_MEM)
        os.makedirs(os.path.join(self.dir, "src", "modules", "ble"))
        self.spam = os.path.join(self.dir, "src", "modules", "ble", "ble_spam.cpp")
        with open(self.spam, "w", encoding="utf-8", newline="\r\n") as f:
            f.write(BLE_SPAM)
        self.kbd = os.path.join(self.dir, "src", "core", "mykeyboard.cpp")
        with open(self.kbd, "w", encoding="utf-8", newline="\r\n") as f:
            f.write(KEYBOARD)

    def tearDown(self):
        shutil.rmtree(self.dir)

    def read(self):
        with open(self.path, "rb") as f:
            return f.read().decode("utf-8")

    def test_ble_ligado_pula_a_conferencia(self):
        patch_bruce.main(self.dir)
        text = self.read().replace("\r\n", "\n")
        self.assertIn("#include <esp_bt.h>", text)
        guard = "if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED) return true;"
        # antes da conferencia do bloco DMA
        self.assertLess(text.index(guard), text.index("radioLargestDmaBlock() >="))

    def test_sem_memoria_reinicia_no_bruce(self):
        patch_bruce.main(self.dir)
        text = self.read().replace("\r\n", "\n")
        # aviso + reinicio no lugar do erro, e o displayWarning declarado depois do WiFi.h
        self.assertLess(text.index("esp_restart();"), text.index("    return false;"))
        self.assertLess(text.index("#include <WiFi.h>"), text.index("void displayWarning("))

    def test_reinicio_do_ble_marca_o_proprio_bruce(self):
        patch_bruce.main(self.dir)
        text = self.read().replace("\r\n", "\n")
        self.assertIn("#include <esp_ota_ops.h>", text)
        marca = "esp_ota_set_boot_partition(esp_ota_get_running_partition());"
        self.assertLess(text.index(marca), text.index("esp_restart();"))

    def test_ble_spam_sai_sem_deinit(self):
        patch_bruce.main(self.dir)
        with open(self.spam, "rb") as f:
            text = f.read().decode("utf-8").replace("\r\n", "\n")
        fim = text.index("static void outra()")
        # so a saida do BLE Spam perde o deinit; o endereco publico continua
        self.assertNotIn("BLEDevice::deinit();", text[:fim])
        self.assertIn("setOwnAddrType(BLE_OWN_ADDR_PUBLIC);", text[:fim])
        self.assertIn("BLEDevice::deinit();", text[fim:])

    def test_teclado_avisa_o_joystick_enquanto_aberto(self):
        patch_bruce.main(self.dir)
        with open(self.kbd, "rb") as f:
            text = f.read().decode("utf-8").replace("\r\n", "\n")
        # a marca existe fora da funcao e e criada no inicio do teclado (apaga ao sair por qualquer return)
        self.assertLess(text.index("extern bool cdKeyboardOpen;"), text.index("String generalKeyboard("))
        guarda = "    CdKeyboardGuard cdKbdGuard; // Cyber-Deck"
        self.assertLess(text.index("touchPoint.Clear();"), text.index(guarda))
        self.assertLess(text.index(guarda), text.index("/* SUPPORT VARIABLES */"))
        self.assertEqual(text.count(guarda), 1)

    def test_idempotente_e_mantem_crlf(self):
        patch_bruce.main(self.dir)
        first = self.read()
        patch_bruce.main(self.dir)
        self.assertEqual(first, self.read())
        self.assertNotIn("\n", first.replace("\r\n", ""))

    def test_ancora_faltando_para_sem_alterar(self):
        with open(self.path, "w", encoding="utf-8", newline="\n") as f:
            f.write("outra versao\n#include <esp_heap_caps.h>\n")
        with self.assertRaises(SystemExit):
            patch_bruce.main(self.dir)
        self.assertEqual(self.read(), "outra versao\n#include <esp_heap_caps.h>\n")


if __name__ == "__main__":
    unittest.main()
