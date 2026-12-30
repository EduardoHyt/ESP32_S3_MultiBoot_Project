#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Gera um arquivo WiGLE 1.4 de teste, com redes falsas, para o cartao do aparelho.

Serve para abrir o mapa do Historico (e o RuView) sem precisar de GPS nem de uma
varredura real: o aparelho le o arquivo como se ele tivesse sido gravado por ele.

O formato e o mesmo do include/wigle_writer.h do launcher; a quebra de linha e
CRLF, como o println() do Arduino grava.

    python tools/gerar_wigle_teste.py --saida E:/geo/wifi_20261215_200000.csv

O trajeto padrao e a Av. Paulista (Metro Consolacao -> Praca Osvaldo Cruz), que
esta coberta pelo mapa offline da Grande SP nos zooms 12 a 17.
"""

import argparse
import io
import math
import os
import random
from datetime import datetime, timedelta

# Iguais aos de include/wigle_writer.h (WIGLE_PRE_HEADER e WIGLE_COL_HEADER).
PRE_HEADER = (
    "WigleWifi-1.4,appRelease=1.0,model=CyberDeck,release=1.0,device=ESP32-S3,"
    "display=ST7789,board=ESP32-S3,brand=CyberDeck"
)
COL_HEADER = (
    "MAC,SSID,AuthMode,FirstSeen,Channel,RSSI,CurrentLatitude,CurrentLongitude,"
    "AltitudeMeters,AccuracyMeters,Type"
)

# Av. Paulista, de ponta a ponta (~2,7 km).
PAULISTA = (-23.55580, -46.66200, -23.57270, -46.64330)

# Os mesmos textos que o wigle_auth() do launcher produz.
AUTENTICACOES = [
    "[OPEN]",
    "[WPA2-PSK]",
    "[WPA2-PSK]",
    "[WPA2-PSK]",
    "[WPA-WPA2-PSK]",
    "[WPA3-PSK]",
    "[WPA2-WPA3-PSK]",
    "[WEP]",
]

NOMES = [
    "VIVO-FIBRA", "NET_CLARO", "TIM_LIVE", "GVT-HOME", "OI_WIFI",
    "Starbucks", "MASP_Visitantes", "CONJUNTO_NACIONAL", "Itau_Clientes",
    "Bradesco_WiFi", "PAULISTA_LIVRE", "Metro_Trianon", "Livraria_Cultura",
    "FIESP_Guest", "Hotel_Paulista", "Casa_das_Rosas", "Sesc_Paulista",
    "Shopping_Center_3", "iPlace_Loja", "Padaria_Bella",
]

CANAIS = [1, 1, 6, 6, 11, 11, 3, 9, 36, 40, 44, 149]

ALTITUDE_M = 760.0   # altitude media da Av. Paulista
PRECISAO_M = 8.0     # AccuracyMeters plausivel para um fix bom
SEGUNDOS_ENTRE = 7   # intervalo entre uma rede e a seguinte no FirstSeen


def gerar_linhas(redes=60, semente=20261215, inicio=None, trajeto=PAULISTA,
                 desvio=0.0006):
    """Devolve a lista de linhas do arquivo (cabecalhos + uma por rede)."""
    if redes < 1:
        raise ValueError("redes tem de ser pelo menos 1")
    if inicio is None:
        inicio = datetime(2026, 12, 15, 20, 0, 0)
    lat0, lon0, lat1, lon1 = trajeto
    sorteio = random.Random(semente)

    linhas = [PRE_HEADER, COL_HEADER]
    for i in range(redes):
        # Anda do inicio ao fim do trajeto, com um desvio para os pontos nao
        # sairem numa reta perfeita (uma reta nao testa bem o desenho do mapa).
        f = i / float(redes - 1) if redes > 1 else 0.0
        lat = lat0 + (lat1 - lat0) * f + (sorteio.random() - 0.5) * desvio
        lon = lon0 + (lon1 - lon0) * f + (sorteio.random() - 0.5) * desvio

        # 02:... e um MAC local administrado: nao colide com fabricante real.
        mac = "02:%02X:%02X:%02X:%02X:%02X" % tuple(
            sorteio.randrange(256) for _ in range(5))

        ssid = NOMES[i % len(NOMES)]
        if i >= len(NOMES):
            ssid = "%s_%d" % (ssid, i // len(NOMES) + 1)

        quando = (inicio + timedelta(seconds=i * SEGUNDOS_ENTRE))
        linhas.append(
            "%s,%s,%s,%s,%d,%d,%.6f,%.6f,%.1f,%.1f,WIFI" % (
                mac,
                ssid,
                AUTENTICACOES[sorteio.randrange(len(AUTENTICACOES))],
                quando.strftime("%Y-%m-%d %H:%M:%S"),
                sorteio.choice(CANAIS),
                -sorteio.randrange(38, 92),
                lat,
                lon,
                ALTITUDE_M,
                PRECISAO_M,
            )
        )
    return linhas


def quadrado(lat, lon, z):
    """Quadrado /mapa/<z>/<x>/<y>.565 que contem o ponto (padrao slippy map)."""
    n = 2 ** z
    x = int((lon + 180.0) / 360.0 * n)
    r = math.radians(lat)
    y = int((1.0 - math.log(math.tan(r) + 1.0 / math.cos(r)) / math.pi) / 2.0 * n)
    return x, y


def conferir_mapa(linhas, raiz_mapa, zooms=(12, 13, 14, 15, 16, 17)):
    """Devolve a lista de quadrados do mapa que faltam para esses pontos."""
    faltando, vistos = [], set()
    for linha in linhas[2:]:
        campos = linha.split(",")
        lat, lon = float(campos[6]), float(campos[7])
        for z in zooms:
            x, y = quadrado(lat, lon, z)
            if (z, x, y) in vistos:
                continue
            vistos.add((z, x, y))
            caminho = os.path.join(raiz_mapa, str(z), str(x), "%d.565" % y)
            if not os.path.exists(caminho):
                faltando.append(caminho)
    return faltando


def gravar(destino, linhas):
    pasta = os.path.dirname(destino)
    if pasta:
        os.makedirs(pasta, exist_ok=True)
    # CRLF: o println() do Arduino grava assim, e e o que o aparelho releria.
    with io.open(destino, "w", encoding="ascii", newline="\r\n") as fh:
        fh.write(u"\n".join(linhas) + u"\n")


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--saida", required=True,
                   help="arquivo a gravar, ex.: E:/geo/wifi_20261215_200000.csv")
    p.add_argument("--redes", type=int, default=60, help="quantas redes (padrao 60)")
    p.add_argument("--semente", type=int, default=20261215,
                   help="semente do sorteio: a mesma semente gera o mesmo arquivo")
    p.add_argument("--mapa", default=None,
                   help="raiz do mapa (ex.: E:/mapa) para conferir se os quadrados existem")
    args = p.parse_args()

    linhas = gerar_linhas(redes=args.redes, semente=args.semente)
    gravar(args.saida, linhas)
    print("gravado: %s (%d redes)" % (args.saida, len(linhas) - 2))

    if args.mapa:
        faltando = conferir_mapa(linhas, args.mapa)
        if faltando:
            print("ATENCAO: %d quadrado(s) do mapa faltando, ex.: %s"
                  % (len(faltando), faltando[0]))
        else:
            print("mapa: todos os quadrados desses pontos estao no cartao")


if __name__ == "__main__":
    main()
