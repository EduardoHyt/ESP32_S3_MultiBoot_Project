"""Confere que a calibracao do touch do Bruce (interface.cpp) e a mesma do launcher."""
import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent


def defines(path, prefix):
    text = (ROOT / path).read_text(encoding="utf-8")
    return {m.group(1): int(m.group(2))
            for m in re.finditer(r"#define\s+%s(\w+)\s+(\d+)" % prefix, text)}


class BruceTouchCalTest(unittest.TestCase):
    def test_calibracao_igual_ao_launcher(self):
        launcher = defines("include/xpt2046.h", "XPT_CAL_")
        bruce = defines("firmwares/bruce/cyberdeck/interface.cpp", "CD_TOUCH_")
        # O CYD28 le os eixos ao contrario da TFT_eSPI: o swap do launcher vira "sem troca".
        self.assertEqual(launcher["SWAP_XY"], 1)
        self.assertEqual(bruce["ROT"], 0)
        self.assertEqual(launcher["INVERT_X"], 0)
        self.assertEqual(launcher["INVERT_Y"], 0)
        self.assertEqual(bruce["X0"], launcher["X_MIN"])
        self.assertEqual(bruce["X1"], launcher["X_MAX"])
        self.assertEqual(bruce["Y0"], launcher["Y_MIN"])
        self.assertEqual(bruce["Y1"], launcher["Y_MAX"])


    def test_reinicio_volta_ao_launcher(self):
        text = (ROOT / "firmwares/bruce/cyberdeck/interface.cpp").read_text(encoding="utf-8")
        self.assertEqual(text.count('extern "C" bool verifyRollbackLater() { return true; }'), 1)

    def test_joystick_nos_pinos_do_launcher(self):
        pins = defines("include/pinout_config.h", "PIN_JOY_")
        bruce = defines("firmwares/bruce/cyberdeck/interface.cpp", "CD_JOY_")
        self.assertEqual(bruce, pins)


if __name__ == "__main__":
    unittest.main()
