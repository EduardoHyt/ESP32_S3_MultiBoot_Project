import os
import struct
import unittest

import flash_firmwares as ff

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def app_image(chip_id=9, body=1000, sha_tail=b"\x22", magic=0xABCD5432):
    """Imagem de app ESP valida: 1 segmento, checksum alinhado a 16, SHA-256 anexado."""
    hdr = bytearray(24)
    hdr[0] = 0xE9
    hdr[1] = 1
    struct.pack_into("<H", hdr, 12, chip_id)
    hdr[23] = 1  # hash anexado
    img = bytes(hdr) + struct.pack("<II", 0x42000020, body) + struct.pack("<I", magic) + b"\x11" * (body - 4)
    img += b"\x00" * (15 - len(img) % 16) + b"\xab"  # padding + checksum
    return img + b"\x33" * 31 + sha_tail


def merged_image(app, app_off=0x10000, app_size=0x100000):
    """Imagem 'merged': bootloader em 0x0, tabela de particoes em 0x8000, app em app_off."""
    data = bytearray(b"\xff" * (app_off + len(app) + 0x1000))
    data[0] = 0xE9
    entry = struct.pack("<HBBII16sI", 0x50AA, 0, 0x10, app_off, app_size, b"app0", 0)
    data[0x8000:0x8000 + 32] = entry
    data[0x8020:0x8022] = b"\xeb\xeb"
    data[app_off:app_off + len(app)] = app
    return bytes(data)


class PartitionsTest(unittest.TestCase):
    def test_parse_real_csv(self):
        with open(os.path.join(ROOT, "partitions.csv"), encoding="utf-8") as f:
            parts = ff.parse_partitions(f.read())
        self.assertEqual(parts["app1"], (0x190000, 0x440000))
        self.assertEqual(parts["app2"], (0x5D0000, 0x400000))
        self.assertEqual(parts["app3"], (0x9D0000, 0x280000))
        # Sem sobreposicao e sem sobra: cada particao comeca onde a anterior termina.
        order = ["app1", "app2", "app3", "app4", "spiffs"]
        for a, b in zip(order, order[1:]):
            self.assertEqual(parts[a][0] + parts[a][1], parts[b][0], a + "->" + b)
        self.assertEqual(parts["spiffs"][0] + parts["spiffs"][1], 0x1000000)  # 16 MB


class ImageTest(unittest.TestCase):
    def test_bootloader_rejected(self):
        # bootloader.bin: 0xE9, chip S3, mas sem o descritor de app no inicio do 1o segmento
        with self.assertRaises(ValueError):
            ff.check_image(app_image(magic=0x50), 0x440000)

    def test_plain_app_unchanged(self):
        app = app_image()
        self.assertEqual(ff.extract_app(app), app)

    def test_merged_extracts_app(self):
        app = app_image()
        self.assertEqual(ff.extract_app(merged_image(app)), app)

    def test_merged_keeps_app_ending_in_ff(self):
        app = app_image(sha_tail=b"\xff")
        self.assertEqual(ff.extract_app(merged_image(app)), app)

    def test_merged_without_app_is_refused(self):
        data = bytearray(merged_image(app_image()))
        data[0x8000 + 2] = 1  # unica particao vira "data": nenhum app na tabela
        with self.assertRaisesRegex(ValueError, "nenhum app"):
            ff.extract_app(bytes(data))

    def test_image_size(self):
        app = app_image()
        self.assertEqual(ff.image_size(app + b"\xff" * 100), len(app))

    def test_check_accepts_s3(self):
        ff.check_image(app_image(), 0x380000)

    def test_check_rejects_other_chip(self):
        with self.assertRaisesRegex(ValueError, "chip"):
            ff.check_image(app_image(chip_id=0), 0x380000)  # ESP32 classico

    def test_check_rejects_too_big(self):
        with self.assertRaisesRegex(ValueError, "maior"):
            ff.check_image(app_image(body=0x1000), 0x800)

    def test_check_rejects_not_image(self):
        with self.assertRaisesRegex(ValueError, "imagem"):
            ff.check_image(b"PK\x03\x04" + b"\x00" * 40, 0x380000)


class CommandTest(unittest.TestCase):
    def test_build_write_args_offsets(self):
        parts = {"app1": (0x190000, 1), "app2": (0x510000, 1), "app3": (0x890000, 1)}
        args = ff.build_write_args(parts, {"bruce": "b.bin", "ghost": "g.bin", "marauder": "m.bin"})
        self.assertEqual(args, ["0x190000", "b.bin", "0x510000", "g.bin", "0x890000", "m.bin"])

    def test_build_write_args_only_some(self):
        parts = {"app1": (0x190000, 1), "app2": (0x510000, 1), "app3": (0x890000, 1)}
        self.assertEqual(ff.build_write_args(parts, {"marauder": "m.bin"}), ["0x890000", "m.bin"])


if __name__ == "__main__":
    unittest.main()
