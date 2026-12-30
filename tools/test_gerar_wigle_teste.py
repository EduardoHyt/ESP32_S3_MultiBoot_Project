# -*- coding: utf-8 -*-
"""Testes do gerar_wigle_teste.py: o arquivo tem de sair no formato que o
launcher (include/wigle_writer.h) grava e o Historico le."""

import io
import os
import re
import tempfile
import unittest
from datetime import datetime

import gerar_wigle_teste as g


class TestLinhas(unittest.TestCase):
    def test_cabecalhos_batem_com_o_launcher(self):
        linhas = g.gerar_linhas(redes=3)
        # O history_logic.h classifica pelo comeco da 1a linha.
        self.assertTrue(linhas[0].startswith("WigleWifi"))
        self.assertEqual(linhas[1], g.COL_HEADER)
        self.assertEqual(linhas[1].count(","), 10)  # 11 colunas

    def test_uma_linha_por_rede(self):
        for n in (1, 2, 60, 137):
            self.assertEqual(len(g.gerar_linhas(redes=n)), n + 2)

    def test_redes_invalidas(self):
        with self.assertRaises(ValueError):
            g.gerar_linhas(redes=0)

    def test_cada_linha_tem_11_campos_no_formato_certo(self):
        for linha in g.gerar_linhas(redes=60)[2:]:
            campos = linha.split(",")
            self.assertEqual(len(campos), 11, linha)
            self.assertRegex(campos[0], r"^([0-9A-F]{2}:){5}[0-9A-F]{2}$")
            self.assertNotEqual(campos[1], "")
            self.assertIn(campos[2], g.AUTENTICACOES)
            self.assertRegex(campos[3], r"^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}$")
            self.assertGreater(int(campos[4]), 0)          # canal
            self.assertLess(int(campos[5]), 0)             # RSSI
            self.assertEqual(campos[10], "WIFI")

    def test_ssid_nunca_repete(self):
        linhas = g.gerar_linhas(redes=60)[2:]
        ssids = [l.split(",")[1] for l in linhas]
        self.assertEqual(len(set(ssids)), len(ssids))

    def test_ssid_sem_virgula_ou_aspas(self):
        # O wigle_line() do launcher so poe aspas quando precisa; os nomes daqui
        # nao podem precisar, senao o arquivo nao bate com o que ele gravaria.
        for linha in g.gerar_linhas(redes=60)[2:]:
            self.assertNotIn('"', linha.split(",")[1])

    def test_pontos_ficam_dentro_do_trajeto(self):
        lat0, lon0, lat1, lon1 = g.PAULISTA
        folga = 0.001
        for linha in g.gerar_linhas(redes=60)[2:]:
            campos = linha.split(",")
            lat, lon = float(campos[6]), float(campos[7])
            self.assertTrue(min(lat0, lat1) - folga <= lat <= max(lat0, lat1) + folga, linha)
            self.assertTrue(min(lon0, lon1) - folga <= lon <= max(lon0, lon1) + folga, linha)

    def test_firstseen_so_cresce(self):
        # O rvNewest do RuView escolhe o arquivo pela data mais recente.
        datas = [l.split(",")[3] for l in g.gerar_linhas(redes=60)[2:]]
        self.assertEqual(datas, sorted(datas))

    def test_mesma_semente_gera_o_mesmo_arquivo(self):
        self.assertEqual(g.gerar_linhas(redes=20, semente=7),
                         g.gerar_linhas(redes=20, semente=7))
        self.assertNotEqual(g.gerar_linhas(redes=20, semente=7),
                            g.gerar_linhas(redes=20, semente=8))

    def test_inicio_define_a_primeira_data(self):
        linhas = g.gerar_linhas(redes=2, inicio=datetime(2030, 1, 2, 3, 4, 5))
        self.assertEqual(linhas[2].split(",")[3], "2030-01-02 03:04:05")


class TestGravar(unittest.TestCase):
    def test_grava_com_crlf_e_cria_a_pasta(self):
        with tempfile.TemporaryDirectory() as tmp:
            destino = os.path.join(tmp, "geo", "wifi_20261215_200000.csv")
            linhas = g.gerar_linhas(redes=5)
            g.gravar(destino, linhas)
            with io.open(destino, "rb") as fh:
                bruto = fh.read()
            self.assertTrue(bruto.endswith(b"\r\n"))
            self.assertEqual(bruto.count(b"\r\n"), len(linhas))
            self.assertNotIn(b"\n\n", bruto.replace(b"\r\n", b"\n"))  # sem linha vazia
            # ASCII puro: o aparelho nao desenha acento.
            bruto.decode("ascii")


class TestQuadradoDoMapa(unittest.TestCase):
    def test_masp_cai_no_quadrado_conhecido(self):
        # MASP (-23.5614, -46.6559). Os dois quadrados foram conferidos no mapa
        # gerado pelo tools/mapa/gerar_mapa.py: /mapa/12/1517/2323.565 e
        # /mapa/17/48549/74366.565 existem, com 131.072 B (256x256x2) cada.
        self.assertEqual(g.quadrado(-23.5614, -46.6559, 12), (1517, 2323))
        self.assertEqual(g.quadrado(-23.5614, -46.6559, 17), (48549, 74366))

    def test_conferir_mapa_acusa_o_que_falta(self):
        linhas = g.gerar_linhas(redes=2)
        with tempfile.TemporaryDirectory() as tmp:
            faltando = g.conferir_mapa(linhas, tmp, zooms=(12,))
            self.assertTrue(faltando)
            # Cria os quadrados que faltam e o resultado tem de ficar vazio.
            for caminho in faltando:
                os.makedirs(os.path.dirname(caminho), exist_ok=True)
                with io.open(caminho, "wb") as fh:
                    fh.write(b"\x00")
            self.assertEqual(g.conferir_mapa(linhas, tmp, zooms=(12,)), [])


if __name__ == "__main__":
    unittest.main()
