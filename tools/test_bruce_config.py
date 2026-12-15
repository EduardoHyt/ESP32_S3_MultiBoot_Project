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


def corpo_do_post_setup():
    """O corpo de _post_setup_gpio(), que roda depois de o Bruce ler o bruceConf.json."""
    text = (ROOT / "firmwares/bruce/cyberdeck/interface.cpp").read_text(encoding="utf-8")
    inicio = text.index("void _post_setup_gpio()")
    fim = text.index("\n}", inicio)
    return text[inicio:fim]


class BrucePosConfigTest(unittest.TestCase):
    """O _setup_gpio() roda antes da leitura do bruceConf.json: o arquivo sobrepoe o que
    foi definido la. O que precisa valer sempre tem de ser reaplicado no _post_setup_gpio()."""

    def test_gps_reaplicado(self):
        self.assertIn("bruceConfigPins.gps_bus", corpo_do_post_setup())

    def test_i2c_reaplicado(self):
        corpo = corpo_do_post_setup()
        self.assertIn("bruceConfigPins.sys_i2c", corpo)
        self.assertIn("bruceConfigPins.i2c_bus", corpo)

    def test_sys_i2c_fica_sem_pinos(self):
        """O sys_i2c e o barramento que o Bruce supoe ja iniciado pelo init da placa (o
        M5.begin() dos M5Stack). Nesta placa ninguem chama Wire.begin(), e declarar o 8/18
        como sys faz o bus_HAL recusar o caminho do barramento de usuario, que e o unico
        que de fato chama wire->begin(). O PN532 entao nunca e encontrado."""
        text = (ROOT / "firmwares/bruce/cyberdeck/interface.cpp").read_text(encoding="utf-8")
        for linha in text.splitlines():
            if "bruceConfigPins.sys_i2c" in linha and "=" in linha:
                self.assertIn("GPIO_NUM_NC", linha, "sys_i2c tem de ficar sem pinos: " + linha.strip())
        self.assertIn("bruceConfigPins.sys_i2c = {GPIO_NUM_NC, GPIO_NUM_NC}", text)

    def test_modulo_rfid_reaplicado(self):
        corpo = corpo_do_post_setup()
        self.assertIn("bruceConfigPins.rfidModule", corpo)
        self.assertIn("PN532_I2C_MODULE", corpo)


if __name__ == "__main__":
    unittest.main()
