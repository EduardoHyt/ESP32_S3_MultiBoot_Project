"""Desenho do mapa no estilo escuro do launcher, por metatile (4x4 quadrados de 256 px).

Os nomes sao escolhidos no metatile inteiro (1024x1024): um nome que cruzaria a borda do
metatile e descartado, entao nenhum nome sai cortado e o resultado nao depende da ordem
em que os processos geram os blocos.
"""
import math
import os

from PIL import Image, ImageDraw, ImageFont

from . import mvt

META = 4
LADO = 256 * META  # 1024
Z_ORIGEM_MAX = 15  # o PMTiles da Grande SP vai ate o zoom 15

ESTILO = {
    "fundo": (6, 10, 6), "parque": (8, 34, 14), "agua": (4, 30, 48), "predio": (22, 30, 22),
    "rua": (40, 64, 40), "avenida": (90, 170, 80), "rodovia": (150, 230, 70), "trilho": (60, 60, 60),
    "nome": (150, 255, 150), "nome_avenida": (210, 255, 160),
}

PARQUES = {"park", "forest", "wood", "grass", "garden", "cemetery", "golf_course", "nature_reserve",
           "meadow", "playground", "pitch", "national_park", "protected_area"}

# largura das linhas por zoom: (z12-13, z14-15, z16, z17); 0 = nao desenha
LARGURA = {
    "highway": (2, 3, 5, 6),
    "major_road": (1, 2, 4, 5),
    "minor_road": (0, 1, 2, 3),
    "path": (0, 0, 0, 1),
    "rail": (1, 1, 1, 1),
}
COR_VIA = {"highway": "rodovia", "major_road": "avenida", "minor_road": "rua", "path": "rua", "rail": "trilho"}
ORDEM_VIA = {"path": 0, "rail": 1, "minor_road": 2, "major_road": 3, "highway": 4}


def fonte_padrao():
    c = "C:/Windows/Fonts/consola.ttf"
    if os.path.exists(c):
        return ImageFont.truetype(c, 9)
    return ImageFont.load_default(9)


def _faixa_zoom(z):
    return 0 if z <= 13 else (1 if z <= 15 else (2 if z == 16 else 3))


def fontes_origem(z, mx, my):
    """Quadrados (zs, xs, ys) do PMTiles que cobrem o metatile (mx, my) do zoom z."""
    zs = min(z, Z_ORIGEM_MAX)
    d = z - zs
    xs = range((mx * META) >> d, ((mx * META + META - 1) >> d) + 1)
    ys = range((my * META) >> d, ((my * META + META - 1) >> d) + 1)
    return [(zs, x, y) for x in xs for y in ys]


def escolher_rotulos(cands, largura, altura):
    """cands = [(prioridade, nome, (x0, y0, x1, y1))]. Indices aceitos: maior prioridade primeiro,
    nome uma vez so, caixa inteira dentro da area e sem sobrepor outra."""
    aceitos, caixas, nomes = [], [], set()
    for i in sorted(range(len(cands)), key=lambda k: -cands[k][0]):
        _, nome, (x0, y0, x1, y1) = cands[i]
        if nome in nomes:
            continue
        if x0 < 0 or y0 < 0 or x1 > largura or y1 > altura:
            continue
        if any(not (x1 < a0 or x0 > a1 or y1 < b0 or y0 > b1) for a0, b0, a1, b1 in caixas):
            continue
        aceitos.append(i)
        caixas.append((x0, y0, x1, y1))
        nomes.add(nome)
    return aceitos


def desenhar_meta(z, mx, my, ler, fonte):
    """Desenha o metatile (mx, my) do zoom z e devolve os 16 quadrados [(x, y, imagem 256x256)].
    ler(zs, xs, ys) -> bytes do PMTiles (com ou sem gzip) ou None."""
    img = Image.new("RGB", (LADO, LADO), ESTILO["fundo"])
    d = ImageDraw.Draw(img)
    camadas = []  # (origem_x, origem_y, escala, camadas decodificadas)
    for zs, xs, ys in fontes_origem(z, mx, my):
        data = ler(zs, xs, ys)
        if not data:
            continue
        ts = 256 * 2 ** (z - zs)  # lado do quadrado de origem em pixels deste zoom
        camadas.append((xs * ts - mx * LADO, ys * ts - my * LADO, ts, mvt.decode(mvt.descomprimir(data))))

    def feicoes(nome_camada):
        for ox, oy, ts, cam in camadas:
            if nome_camada not in cam:
                continue
            ext, feats = cam[nome_camada]
            k = ts / ext
            for tipo, props, aneis in feats:
                yield tipo, props, [[(ox + px * k, oy + py * k) for px, py in anel] for anel in aneis]

    def poligonos(nome_camada, cor, filtro=None):
        for tipo, props, aneis in feicoes(nome_camada):
            if tipo == 3 and (filtro is None or filtro(props)) :
                for anel in aneis:
                    if len(anel) >= 3:
                        d.polygon(anel, fill=cor)

    poligonos("landuse", ESTILO["parque"], lambda p: p.get("kind") in PARQUES)
    poligonos("landcover", ESTILO["parque"], lambda p: p.get("kind") in ("forest", "grassland", "scrub"))
    poligonos("water", ESTILO["agua"])
    if z >= 16:
        poligonos("buildings", ESTILO["predio"])

    fz = _faixa_zoom(z)
    vias = [f for f in feicoes("roads") if f[0] == 2]
    vias.sort(key=lambda f: ORDEM_VIA.get(f[1].get("kind"), 0))
    cands = []
    for _, props, aneis in vias:
        tipo_via = props.get("kind")
        w = LARGURA.get(tipo_via, (0, 0, 0, 0))[fz]
        if w <= 0:
            continue
        cor = ESTILO[COR_VIA[tipo_via]]
        for anel in aneis:
            if len(anel) < 2:
                continue
            d.line(anel, fill=cor, width=w, joint="curve" if w > 2 else None)
            nome = props.get("name")
            if not nome:
                continue
            if tipo_via in ("highway", "major_road") and z >= 14:
                prio = 2
            elif tipo_via == "minor_road" and z >= 16:
                prio = 1
            else:
                continue
            a, b = max(zip(anel, anel[1:]), key=lambda s: math.dist(s[0], s[1]))
            if math.dist(a, b) < 30:
                continue
            cx, cy = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
            tw = d.textlength(nome, font=fonte)
            cands.append((prio, nome, (cx - tw / 2 - 2, cy - 6, cx + tw / 2 + 2, cy + 6)))

    for i in escolher_rotulos(cands, LADO, LADO):
        prio, nome, (x0, y0, x1, y1) = cands[i]
        d.text(((x0 + x1) / 2, (y0 + y1) / 2), nome, font=fonte, anchor="mm",
               fill=ESTILO["nome_avenida"] if prio == 2 else ESTILO["nome"], stroke_width=1, stroke_fill=(0, 0, 0))

    quads = []
    for i in range(META):
        for j in range(META):
            quads.append((mx * META + i, my * META + j, img.crop((i * 256, j * 256, i * 256 + 256, j * 256 + 256))))
    return quads
