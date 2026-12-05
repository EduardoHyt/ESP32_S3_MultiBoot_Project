"""Confere firmwares/ghost/sdkconfig.cyberdeck contra include/pinout_config.h.

Rodar: cd tools && python -m unittest test_ghost_config -v
"""
import os
import re
import unittest

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PINOUT = os.path.join(PROJ, "include", "pinout_config.h")
CONFIG = os.path.join(PROJ, "firmwares", "ghost", "sdkconfig.cyberdeck")
# Clone do Ghost usado pelo build (opcional: o teste da config mesclada so roda se existir)
GHOST_DIR = os.environ.get("GHOST_DIR", "C:/fw/ghost")
BASE = "configs/sdkconfig.crowpanel_advance28"

PSRAM_PINS = {35, 36, 37}

# chave do sdkconfig (sem CONFIG_) -> #define do pinout_config.h
PIN_MAP = {
    "LV_DISP_SPI_MOSI": "PIN_SPI_MOSI",
    "LV_DISP_SPI_MISO": "PIN_SPI_MISO",
    "LV_DISP_SPI_CLK": "PIN_SPI_SCLK",
    "LV_DISP_SPI_CS": "PIN_TFT_CS",
    "LV_DISP_PIN_DC": "PIN_TFT_DC",
    "LV_DISP_PIN_RST": "PIN_TFT_RST",
    "LV_DISP_PIN_BCKL": "PIN_TFT_BL",
    "I2C_MANAGER_0_SDA": "PIN_I2C_SDA",
    "I2C_MANAGER_0_SCL": "PIN_I2C_SCL",
    "SD_SPI_CS_PIN": "PIN_SD_CS",
    "SD_SPI_CLK_PIN": "PIN_SPI_SCLK",
    "SD_SPI_MISO_PIN": "PIN_SPI_MISO",
    "SD_SPI_MOSI_PIN": "PIN_SPI_MOSI",
    "SUBGHZ_SPI_MOSI_PIN": "PIN_SPI_MOSI",
    "SUBGHZ_SPI_MISO_PIN": "PIN_SPI_MISO",
    "SUBGHZ_SPI_SCK_PIN": "PIN_SPI_SCLK",
    "SUBGHZ_CSN_PIN": "PIN_CC1101_CS",
    "SUBGHZ_GDO0_PIN": "PIN_CC1101_GDO0",
    "NRF24_SPI_MOSI_PIN": "PIN_SPI_MOSI",
    "NRF24_SPI_MISO_PIN": "PIN_SPI_MISO",
    "NRF24_SPI_SCK_PIN": "PIN_SPI_SCLK",
    "NRF24_CSN_PIN": "PIN_NRF24_CS",
    "NRF24_CE_PIN": "PIN_NRF24_CE",
    "NFC_SDA_PIN": "PIN_I2C_SDA",
    "NFC_SCL_PIN": "PIN_I2C_SCL",
    "GPS_UART_RX_PIN": "PIN_GPS_RX",
    "INFRARED_LED_PIN": "PIN_IR_TX",
    "INFRARED_RX_PIN": "PIN_IR_RX",
}

MUST_BE_ON = [
    "ESPTOOLPY_FLASHSIZE_16MB", "SPIRAM", "SPIRAM_MODE_OCT",
    "WITH_SCREEN", "USE_TOUCHSCREEN",
    "LV_TFT_DISPLAY_CONTROLLER_ILI9341", "LV_TFT_DISPLAY_USER_CONTROLLER_ILI9341",
    "LV_DISPLAY_ORIENTATION_LANDSCAPE", "LV_TOUCH_CONTROLLER_FT6X06", "LV_I2C_TOUCH",
    "USING_SPI", "SHARED_TFT_SD_SPI",
    "HAS_GPS", "HAS_SUBGHZ", "HAS_NRF24", "NFC_PN532", "HAS_INFRARED", "HAS_INFRARED_RX",
    # nfc_view.c (v2.2.2) chama chameleon_manager_* sempre que ha NFC, mas o .c so
    # compila com NFC_CHAMELEON: sem ela o link falha (todas as configs oficiais com PN532 ligam)
    "NFC_CHAMELEON",
    # sem particao de coredump no Cyber-Deck: com TO_FLASH o Ghost loga erro a cada boot
    "ESP_COREDUMP_ENABLE_TO_NONE",
]

# Precisam de "n" explicito: a base (CrowPanel 2.8) liga varios deles.
MUST_BE_OFF = [
    "CROWPANEL_ADVANCE_28_LCD", "CROWPANEL_ADVANCE_S3_LCD", "CROWPANEL_ADVANCE_SMALL_SPI_LCD",
    "LV_TFT_DISPLAY_CONTROLLER_ST7789", "LV_TFT_DISPLAY_USER_CONTROLLER_ST7789",
    "HAS_LORA", "HAS_MESHCORE", "HAS_RTC_CLOCK", "NFC_ST25R3916",
    "HAS_BATTERY", "USE_USB_KEYBOARD", "LV_I2C_TOUCH_PORT_1",
    "ESP_COREDUMP_ENABLE_TO_FLASH",
    # 2a porta I2C herdada da CrowPanel em SDA 15 / SCL 16 = NRF24 CE e CC1101 GDO0
    "I2C_MANAGER_1_ENABLED",
]

PIN_KEY = re.compile(r"(PIN|_IO|SPI_(MOSI|MISO|CLK|CS)|I2C_MANAGER_\d_(SDA|SCL)|_SDA|_SCL)")


def parse_defines(path):
    """#define PIN_X 12 -> {"PIN_X": 12}"""
    out = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = re.match(r"\s*#define\s+(PIN_\w+)\s+(-?\d+)", line)
            if m:
                out[m.group(1)] = int(m.group(2))
    return out


def parse_sdkconfig(path):
    """CONFIG_X=v -> {"X": "v"}; '# CONFIG_X is not set' -> {"X": "n"}"""
    out = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            m = re.match(r"CONFIG_(\w+)=(.*)", line)
            if m:
                out[m.group(1)] = m.group(2)
                continue
            m = re.match(r"# CONFIG_(\w+) is not set", line)
            if m:
                out[m.group(1)] = "n"
    return out


def int_pins(cfg):
    pins = {}
    for k, v in cfg.items():
        if PIN_KEY.search(k) and re.fullmatch(r"-?\d+", v):
            pins[k] = int(v)
    return pins


class GhostConfigTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pinout = parse_defines(PINOUT)
        cls.cfg = parse_sdkconfig(CONFIG)

    def test_pins_match_pinout(self):
        for key, define in PIN_MAP.items():
            with self.subTest(key=key):
                self.assertIn(key, self.cfg, f"CONFIG_{key} ausente")
                self.assertEqual(int(self.cfg[key]), self.pinout[define])

    def test_no_psram_pins(self):
        for key, pin in int_pins(self.cfg).items():
            with self.subTest(key=key):
                self.assertNotIn(pin, PSRAM_PINS)

    def test_exit_button_pin_free(self):
        for key, pin in int_pins(self.cfg).items():
            with self.subTest(key=key):
                self.assertNotEqual(pin, self.pinout["PIN_EXIT_BTN"])

    def test_target_and_memory(self):
        self.assertEqual(self.cfg.get("IDF_TARGET"), '"esp32s3"')
        self.assertEqual(self.cfg.get("ESPTOOLPY_FLASHSIZE"), '"16MB"')
        self.assertEqual(self.cfg.get("TFT_WIDTH"), "320")
        self.assertEqual(self.cfg.get("TFT_HEIGHT"), "240")
        self.assertEqual(self.cfg.get("LV_HOR_RES_MAX"), "320")
        self.assertEqual(self.cfg.get("LV_VER_RES_MAX"), "240")
        # lvgl_tft/Kconfig: 0 retrato, 1 retrato invertido, 2 paisagem, 3 paisagem invertida
        self.assertEqual(self.cfg.get("LV_DISPLAY_ORIENTATION"), "2")
        # PN532 usa I2C_NUM_0 fixo: o touch precisa estar na mesma porta para compartilhar
        self.assertEqual(self.cfg.get("LV_I2C_TOUCH_PORT"), "0")

    def test_touch_mapping_matches_launcher(self):
        """ft6x36.c troca X/Y e depois inverte, como o touch_map do launcher (ft6336.h)."""
        with open(os.path.join(PROJ, "include", "ft6336.h"), encoding="utf-8") as f:
            text = f.read()

        def launcher(name):
            return re.search(rf"#define FT6336_{name}\s+(\d)", text).group(1) == "1"

        for ghost_key, name in [("LV_FT6X36_SWAPXY", "SWAP_XY"), ("LV_FT6X36_INVERT_X", "INVERT_X"),
                                ("LV_FT6X36_INVERT_Y", "INVERT_Y")]:
            with self.subTest(key=ghost_key):
                self.assertEqual(self.cfg.get(ghost_key) == "y", launcher(name))

    def test_radios_on(self):
        for key in MUST_BE_ON:
            with self.subTest(key=key):
                self.assertEqual(self.cfg.get(key), "y")

    def test_unsupported_off(self):
        for key in MUST_BE_OFF:
            with self.subTest(key=key):
                self.assertEqual(self.cfg.get(key), "n", f"CONFIG_{key} precisa de 'is not set'")

    @unittest.skipUnless(os.path.isfile(os.path.join(GHOST_DIR, BASE)), "clone do Ghost ausente")
    def test_merged_with_base_has_no_bad_pins(self):
        """Base + overrides (o ultimo vence): nenhum pino herdado cai na PSRAM ou no botao de sair."""
        merged = parse_sdkconfig(os.path.join(GHOST_DIR, BASE))
        merged.update(self.cfg)
        on = {k for k, v in merged.items() if v == "y"}
        for key, pin in int_pins(merged).items():
            # pinos de funcoes desligadas (ex.: LoRa) nao importam
            if key.startswith(("LORA_", "RTC_I2C_", "STATUS_DISPLAY_", "BQ27220_", "MAX17048_")):
                continue
            with self.subTest(key=key):
                self.assertNotIn(pin, PSRAM_PINS | {self.pinout["PIN_EXIT_BTN"]})
        self.assertNotIn("HAS_LORA", on)


if __name__ == "__main__":
    unittest.main()
