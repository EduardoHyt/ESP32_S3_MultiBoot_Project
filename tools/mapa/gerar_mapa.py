"""Gera os quadrados do mapa offline (<saida>/mapa/<z>/<x>/<y>.565) a partir de um .pmtiles.

Uso:
    python tools/mapa/gerar_mapa.py --entrada C:/mapa/grande_sp.pmtiles --saida C:/mapa/saida
        [--zooms 12-17] [--bbox -47.21,-24.06,-46.18,-23.18] [--processos N]
    python tools/mapa/gerar_mapa.py --saida C:/mapa/saida --vista lon,lat,z,arquivo.png

Retoma de onde parou: quadrado ja gravado (131072 bytes) e pulado. Dados (c) OpenStreetMap.
"""
import argparse
import multiprocessing
import os
import sys
import time

if __name__ == "__main__":  # rodando como script: torna o pacote "mapa" importavel
    sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from mapa import render, tiles  # noqa: E402

BBOX_GRANDE_SP = (-47.21, -24.06, -46.18, -23.18)


def metatiles(bbox, z):
    xs, ys = tiles.tiles_da_area(bbox, z)
    m = render.META
    return [(mx, my) for mx in range(xs.start // m, (xs.stop - 1) // m + 1)
            for my in range(ys.start // m, (ys.stop - 1) // m + 1)]


def _quadrados_na_area(z, mx, my, xs, ys):
    m = render.META
    return [(x, y) for x in range(mx * m, mx * m + m) for y in range(my * m, my * m + m) if x in xs and y in ys]


def _abrir_leitor(entrada):
    from pmtiles.reader import MmapSource, Reader  # so a geracao real precisa do pmtiles
    rd = Reader(MmapSource(open(entrada, "rb")))
    return lambda z, x, y: rd.get(z, x, y)


_ler_proc = None
_fonte_proc = None


def _iniciar_processo(entrada):
    global _ler_proc, _fonte_proc
    _ler_proc = _abrir_leitor(entrada)
    _fonte_proc = render.fonte_padrao()


def _fazer_meta(args, ler=None, fonte=None):
    z, mx, my, saida, bbox = args
    xs, ys = tiles.tiles_da_area(bbox, z)
    alvo = set(_quadrados_na_area(z, mx, my, xs, ys))
    n = 0
    for x, y, img in render.desenhar_meta(z, mx, my, ler or _ler_proc, fonte or _fonte_proc):
        c = tiles.caminho(saida, z, x, y)
        if (x, y) in alvo and not tiles.feito(c):
            tiles.gravar_atomico(c, tiles.rgb565_be(img))
            n += 1
    return n


def gerar(entrada, saida, zooms, bbox, processos, ler=None):
    """Gera os zooms pedidos. ler (opcional, para teste) substitui o .pmtiles e roda num processo so."""
    t0 = time.time()
    gravados = pulados = 0
    trabalho = []
    for z in zooms:
        xs, ys = tiles.tiles_da_area(bbox, z)
        for mx, my in metatiles(bbox, z):
            quads = _quadrados_na_area(z, mx, my, xs, ys)
            if all(tiles.feito(tiles.caminho(saida, z, x, y)) for x, y in quads):
                pulados += len(quads)
            else:
                trabalho.append((z, mx, my, saida, bbox))
    total = len(trabalho)

    def progresso(feitos):
        if feitos % 50 == 0 or feitos == total:
            dt = time.time() - t0
            resta = dt / feitos * (total - feitos) if feitos else 0
            print("metatiles %d/%d  z%d  %.0f s  faltam ~%.0f min" % (feitos, total, trabalho[feitos - 1][0],
                                                                      dt, resta / 60), flush=True)

    if ler is not None or processos <= 1:
        leitor = ler or _abrir_leitor(entrada)
        fonte = render.fonte_padrao()
        for i, t in enumerate(trabalho, 1):
            gravados += _fazer_meta(t, leitor, fonte)
            progresso(i)
    else:
        with multiprocessing.Pool(processos, initializer=_iniciar_processo, initargs=(entrada,)) as pool:
            for i, n in enumerate(pool.imap_unordered(_fazer_meta, trabalho, chunksize=4), 1):
                gravados += n
                progresso(i)
    return {"gravados": gravados, "pulados": pulados, "segundos": time.time() - t0}


def compor_vista(saida, lon, lat, z, w=320, h=240):
    """Vista w x h centrada em (lon, lat), montada com os .565 gravados; quadrado ausente = preto."""
    from PIL import Image
    cx, cy = tiles.lonlat_para_pixel(lon, lat, z)
    x0, y0 = int(cx - w / 2), int(cy - h / 2)
    vista = Image.new("RGB", (w, h), (0, 0, 0))
    for tx in range(x0 // 256, (x0 + w - 1) // 256 + 1):
        for ty in range(y0 // 256, (y0 + h - 1) // 256 + 1):
            c = tiles.caminho(saida, z, tx, ty)
            if tiles.feito(c):
                with open(c, "rb") as f:
                    vista.paste(tiles.de_rgb565_be(f.read()), (tx * 256 - x0, ty * 256 - y0))
    return vista


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--entrada", help="arquivo .pmtiles (ex.: C:/mapa/grande_sp.pmtiles)")
    ap.add_argument("--saida", required=True, help="pasta de saida (o mapa vai em <saida>/mapa)")
    ap.add_argument("--zooms", default="12-17")
    ap.add_argument("--bbox", default=",".join(str(v) for v in BBOX_GRANDE_SP), help="lon_min,lat_min,lon_max,lat_max")
    ap.add_argument("--processos", type=int, default=max(1, (os.cpu_count() or 2) - 2))
    ap.add_argument("--vista", help="lon,lat,z,arquivo.png: so compoe uma vista 320x240 (ampliada 3x)")
    a = ap.parse_args(argv)

    if a.vista:
        lon, lat, z, arq = a.vista.split(",", 3)
        from PIL import Image
        img = compor_vista(a.saida, float(lon), float(lat), int(z))
        img.resize((img.width * 3, img.height * 3), Image.NEAREST).save(arq)
        print("vista:", arq)
        return 0
    if not a.entrada:
        ap.error("--entrada e obrigatoria para gerar")
    z0, _, z1 = a.zooms.partition("-")
    zooms = list(range(int(z0), int(z1 or z0) + 1))
    bbox = tuple(float(v) for v in a.bbox.split(","))
    r = gerar(a.entrada, a.saida, zooms, bbox, a.processos)
    print("fim: gravados %d, pulados %d, %.0f s" % (r["gravados"], r["pulados"], r["segundos"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
