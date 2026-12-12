"""Confere que launcher, Bruce, Marauder e Ghost leem o GPS no mesmo pino e nao transmitem."""
import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent


def ler(caminho):
    return (ROOT / caminho).read_text(encoding="utf-8")


def numero(padrao, caminho):
    return int(re.search(padrao, ler(caminho), re.M).group(1))


class GpsPinosTest(unittest.TestCase):
    def test_launcher(self):
        self.assertEqual(numero(r"#define PIN_GPS_RX\s+(-?\d+)", "include/pinout_config.h"), 17)
        self.assertEqual(numero(r"#define PIN_GPS_TX\s+\(?(-?\d+)", "include/pinout_config.h"), -1)

    def test_marauder_usa_gps_tx_como_entrada(self):
        # Serial2.begin(baud, modo, GPS_TX, GPS_RX): GPS_TX e o TX do modulo (entrada da placa)
        self.assertEqual(numero(r"#define GPS_TX (-?\d+)", "firmwares/marauder/patch_marauder.py"), 17)
        self.assertEqual(numero(r"#define GPS_RX (-?\d+)", "firmwares/marauder/patch_marauder.py"), -1)

    def test_bruce_aplica_depois_de_ler_o_arquivo(self):
        src = ler("firmwares/bruce/cyberdeck/interface.cpp")
        linha = "bruceConfigPins.gps_bus = {(gpio_num_t)17, GPIO_NUM_NC};"
        antes, depois = src.split("void _post_setup_gpio()")
        self.assertIn(linha, antes)
        self.assertIn(linha, depois)

    def test_ghost(self):
        cfg = "firmwares/ghost/sdkconfig.cyberdeck"
        self.assertEqual(numero(r"^CONFIG_GPS_UART_RX_PIN=(\d+)", cfg), 17)
        self.assertNotEqual(numero(r"^CONFIG_LV_TOUCH_PIN_IRQ=(\d+)", cfg), 17)


if __name__ == "__main__":
    unittest.main()
