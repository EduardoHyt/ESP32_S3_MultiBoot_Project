"""Confere a tabela de particoes: apps no lugar de sempre e dados sem sobreposicao."""
import os
import unittest

import flash_firmwares

with open(os.path.join(flash_firmwares.ROOT, "partitions.csv"), encoding="utf-8") as f:
    P = flash_firmwares.parse_partitions(f.read())


class ParticoesTest(unittest.TestCase):
    def test_apps_nao_mudam(self):
        esperado = {"otadata": (0xE000, 0x2000), "app0": (0x10000, 0x180000),
                    "app1": (0x190000, 0x440000), "app2": (0x5D0000, 0x400000),
                    "app3": (0x9D0000, 0x280000), "app4": (0xC50000, 0x2C0000)}
        for nome, valor in esperado.items():
            self.assertEqual(P[nome], valor, nome)

    def test_dados_separados(self):
        self.assertEqual(P["nvs"], (0xF10000, 0x10000))
        self.assertEqual(P["spiffs"], (0xF20000, 0xB0000))
        self.assertEqual(P["marauder"], (0xFD0000, 0x30000))

    def test_sem_sobreposicao_ate_16mb(self):
        fim = 0x9000
        for inicio, tam in sorted(P.values()):
            self.assertGreaterEqual(inicio, fim)
            fim = inicio + tam
        self.assertEqual(fim, 0x1000000)


if __name__ == "__main__":
    unittest.main()
