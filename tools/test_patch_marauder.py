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

# Inicio literal do SDInterface::runUpdate no Marauder v1.21.0 (commit d9197cf).
SD_FAKE = (
    '#include "SDInterface.h"\n\n'
    "void SDInterface::runUpdate(String file_name) {\n"
    '  if (file_name == "")\n'
    '    file_name = "/update.bin";\n\n'
    "  File updateBin = SD.open(file_name);\n"
    "  if (Update.begin(updateBin.size())) {}\n"
    "}\n"
)

FAKE = {
    "configs.h": "#ifndef configs_h\n  //// END BOARD TARGETS\n#endif\n",
    "ft6336.h": '#include <Wire.h>\n#include "ws_c5_exio.h"\n\n' + pm.FT_OLD + "\n",
    "esp32_marauder.ino": pm.INO_INCLUDE_OLD + "\n" + pm.INO_LOOP_OLD + "\n}\n",
    "SDInterface.cpp": SD_FAKE,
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
