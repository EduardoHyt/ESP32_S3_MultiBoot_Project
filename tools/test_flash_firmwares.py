import os
import struct
import tempfile
import shutil
import unittest
from datetime import datetime
from unittest import mock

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


def D(n):
    return datetime(2026, 12, 10, 12, 0, n)


class PartitionsTest(unittest.TestCase):
    def test_parse_real_csv(self):
        with open(os.path.join(ROOT, "partitions.csv"), encoding="utf-8") as f:
            parts = ff.parse_partitions(f.read())
        self.assertEqual(parts["app1"], (0x190000, 0x440000))
        self.assertEqual(parts["app2"], (0x5D0000, 0x400000))
        self.assertEqual(parts["app3"], (0x9D0000, 0x280000))
        # Sem sobreposicao e sem sobra: cada particao comeca onde a anterior termina.
        order = ["app1", "app2", "app3", "app4", "nvs", "spiffs", "marauder"]
        for a, b in zip(order, order[1:]):
            self.assertEqual(parts[a][0] + parts[a][1], parts[b][0], a + "->" + b)
        self.assertEqual(parts["marauder"][0] + parts["marauder"][1], 0x1000000)  # 16 MB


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


class CopiasTest(unittest.TestCase):
    def setUp(self):
        self.p = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.p)

    def test_guarda_tres_e_so_do_firmware(self):
        ff.guardar(self.p, "ghost", b"g", D(0))
        outro = os.path.join(self.p, "bruce-meu.bin")
        open(outro, "wb").close()
        for n in range(1, 6):
            ff.guardar(self.p, "bruce", bytes([n]), D(n))
        self.assertEqual(len(ff.copias(self.p, "bruce")), 3)
        self.assertEqual(len(ff.copias(self.p, "ghost")), 1)
        self.assertTrue(os.path.exists(outro))

    def test_nao_guarda_repetido(self):
        self.assertTrue(ff.guardar(self.p, "bruce", b"a", D(1)))
        self.assertFalse(ff.guardar(self.p, "bruce", b"a", D(2)))

    def test_anterior(self):
        self.assertIsNone(ff.anterior(self.p, "bruce"))
        ff.guardar(self.p, "bruce", b"a", D(1))
        self.assertIsNone(ff.anterior(self.p, "bruce"))
        ff.guardar(self.p, "bruce", b"b", D(2))
        with open(ff.anterior(self.p, "bruce"), "rb") as f:
            self.assertEqual(f.read(), b"a")


class GravarTest(unittest.TestCase):
    CMD = ["esptool", "--chip", "esp32s3", "write_flash", "0x0", "x"]

    def test_falha_tenta_uma_vez_em_modo_manual(self):
        vistos = []

        def rodar(cmd):
            vistos.append(cmd)
            return 2 if len(vistos) == 1 else 0

        self.assertEqual(ff.gravar(self.CMD, False, lambda: None, rodar), 0)
        i = vistos[1].index("--before")
        self.assertEqual(vistos[1][i + 1], "no_reset")
        self.assertLess(i, vistos[1].index("write_flash"))

    def test_sem_terminal_nao_espera(self):
        vistos = []
        self.assertEqual(ff.gravar(self.CMD, False, None, lambda cmd: vistos.append(cmd) or 2), 2)
        self.assertEqual(len(vistos), 1)

    def test_manual_ja_comeca_sem_reset(self):
        vistos = []
        ff.gravar(self.CMD, True, lambda: None, lambda cmd: vistos.append(cmd) or 0)
        self.assertEqual(len(vistos), 1)
        self.assertIn("no_reset", vistos[0])


class MainTest(unittest.TestCase):
    def setUp(self):
        self.p = tempfile.mkdtemp()
        self.bin = os.path.join(self.p, "x.bin")
        with open(self.bin, "wb") as f:
            f.write(app_image())
        self.copias = os.path.join(self.p, "gravados")

    def tearDown(self):
        shutil.rmtree(self.p)

    def roda(self, rc, *args, tabela=None):
        with mock.patch.object(ff, "GRAVADOS", self.copias), \
             mock.patch.object(ff, "find_esptool", return_value=["esptool"]), \
             mock.patch.object(ff, "ler_tabela", return_value=tabela) as self.leu, \
             mock.patch.object(ff, "gravar", return_value=rc) as g:
            return ff.main(["--port", "COM9"] + list(args)), g

    @staticmethod
    def tabela_bin(parts):
        """Tabela binaria como a da flash, a partir de {label: (offset, size)}."""
        out = b""
        for label, (off, size) in parts.items():
            out += b"\xaa\x50" + struct.pack("<BBII", 0, 0x10, off, size) + label.encode().ljust(16, b"\0") + b"\0" * 4
        return out + b"\xff" * 32

    def test_tabela_igual_grava(self):
        with open(os.path.join(ff.ROOT, "partitions.csv"), encoding="utf-8") as f:
            parts = ff.parse_partitions(f.read())
        rc, g = self.roda(0, "--bruce", self.bin, tabela=self.tabela_bin(parts))
        self.assertEqual(rc, 0)
        g.assert_called_once()

    def test_tabela_antiga_nao_grava(self):
        with open(os.path.join(ff.ROOT, "partitions.csv"), encoding="utf-8") as f:
            parts = ff.parse_partitions(f.read())
        parts["app1"] = (0x190000, 0x380000)  # Bruce com outro tamanho
        with mock.patch.object(ff, "gravar") as nao_chamar:
            with self.assertRaises(SystemExit) as ctx:
                self.roda(0, "--bruce", self.bin, tabela=self.tabela_bin(parts))
            nao_chamar.assert_not_called()
        self.assertIn("app1", str(ctx.exception))

    def test_tabela_diferente_em_outra_particao_nao_impede(self):
        with open(os.path.join(ff.ROOT, "partitions.csv"), encoding="utf-8") as f:
            parts = ff.parse_partitions(f.read())
        parts["app3"] = (0x9D0000, 0x100000)
        rc, _ = self.roda(0, "--launcher", self.bin, tabela=self.tabela_bin(parts))
        self.assertEqual(rc, 0)

    def test_sem_conferir_e_manual_nao_leem_a_placa(self):
        self.roda(0, "--bruce", self.bin, "--sem-conferir")
        self.leu.assert_not_called()
        self.roda(0, "--bruce", self.bin, "--manual")
        self.leu.assert_not_called()

    def test_leitura_falhou_grava_com_aviso(self):
        rc, g = self.roda(0, "--bruce", self.bin, tabela=None)
        self.assertEqual(rc, 0)
        g.assert_called_once()

    def test_sucesso_copia(self):
        rc, g = self.roda(0, "--launcher", self.bin)
        self.assertEqual(rc, 0)
        self.assertIn("0x10000", g.call_args[0][0])
        self.assertEqual(len(ff.copias(self.copias, "launcher")), 1)

    def test_falha_nao_copia(self):
        rc, _ = self.roda(2, "--bruce", self.bin)
        self.assertEqual(rc, 2)
        self.assertEqual(ff.copias(self.copias, "bruce"), [])

    def test_dry_run_nao_copia(self):
        self.roda(0, "--bruce", self.bin, "--dry-run")
        self.assertEqual(ff.copias(self.copias, "bruce"), [])

    def test_erro_ao_copiar_e_so_aviso(self):
        with mock.patch.object(ff, "guardar", side_effect=OSError("cheio")):
            rc, _ = self.roda(0, "--bruce", self.bin)
        self.assertEqual(rc, 0)

    def test_voltar_grava_a_penultima(self):
        ff.guardar(self.copias, "bruce", app_image(), D(1))
        ff.guardar(self.copias, "bruce", b"b", D(2))
        rc, g = self.roda(0, "--voltar", "bruce")
        self.assertEqual(rc, 0)
        self.assertIn("0x190000", g.call_args[0][0])

    def test_voltar_sem_penultima_recusa(self):
        with self.assertRaises(SystemExit):
            self.roda(0, "--voltar", "bruce")

    def test_voltar_com_arquivo_do_mesmo_firmware_recusa(self):
        ff.guardar(self.copias, "bruce", app_image(), D(1))
        ff.guardar(self.copias, "bruce", b"b", D(2))
        with self.assertRaises(SystemExit):
            self.roda(0, "--voltar", "bruce", "--bruce", self.bin)


if __name__ == "__main__":
    unittest.main()
