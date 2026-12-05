"""Testes do gerador do mapa offline (tools/mapa). Rodar: cd tools && python -m unittest test_gerar_mapa"""
import gzip
import os
import tempfile
import unittest

from PIL import Image

from mapa import mvt, tiles


# ---------- codificador MVT minimo, so para os testes ----------
def _varint(v):
    out = bytearray()
    while True:
        b = v & 0x7F
        v >>= 7
        if v:
            out.append(b | 0x80)
        else:
            out.append(b)
            return bytes(out)


def _campo(num, tipo, payload):
    chave = _varint((num << 3) | tipo)
    if tipo == 0:
        return chave + _varint(payload)
    return chave + _varint(len(payload)) + payload


def _zz(v):
    return (v << 1) ^ (v >> 31)


def _geom(tipo, aneis):
    cmds, x, y = [], 0, 0
    for anel in aneis:
        pts = anel[:-1] if tipo == 3 else anel
        cmds.append((1 & 7) | (1 << 3))
        cmds += [_zz(pts[0][0] - x), _zz(pts[0][1] - y)]
        x, y = pts[0]
        cmds.append((2 & 7) | ((len(pts) - 1) << 3))
        for px, py in pts[1:]:
            cmds += [_zz(px - x), _zz(py - y)]
            x, y = px, py
        if tipo == 3:
            cmds.append((7 & 7) | (1 << 3))
    return b"".join(_varint(c) for c in cmds)


def _tile(camada, extent, feats):
    chaves, valores, corpo = [], [], b""
    for tipo, props, aneis in feats:
        tags = []
        for k, v in props.items():
            if k not in chaves:
                chaves.append(k)
            if v not in valores:
                valores.append(v)
            tags += [chaves.index(k), valores.index(v)]
        f = _campo(2, 2, b"".join(_varint(t) for t in tags)) + _campo(3, 0, tipo) + _campo(4, 2, _geom(tipo, aneis))
        corpo += _campo(2, 2, f)
    corpo += b"".join(_campo(3, 2, k.encode()) for k in chaves)
    corpo += b"".join(_campo(4, 2, _campo(1, 2, v.encode())) for v in valores)
    layer = _campo(15, 0, 2) + _campo(1, 2, camada.encode()) + corpo + _campo(5, 0, extent)
    return _campo(3, 2, layer)


class TestMvt(unittest.TestCase):
    def test_decode_linha_com_tags(self):
        data = _tile("roads", 4096, [(2, {"kind": "major_road", "name": "Avenida Paulista"},
                                      [[(0, 0), (100, 50), (200, 50)]])])
        ext, feats = mvt.decode(data)["roads"]
        self.assertEqual(ext, 4096)
        self.assertEqual(feats[0][0], 2)
        self.assertEqual(feats[0][1], {"kind": "major_road", "name": "Avenida Paulista"})
        self.assertEqual(feats[0][2], [[(0, 0), (100, 50), (200, 50)]])

    def test_decode_poligono_fecha(self):
        data = _tile("water", 4096, [(3, {"kind": "water"}, [[(0, 0), (10, 0), (10, 10), (0, 0)]])])
        _, feats = mvt.decode(data)["water"]
        anel = feats[0][2][0]
        self.assertEqual(feats[0][0], 3)
        self.assertEqual(anel[0], anel[-1])
        self.assertEqual(anel, [(0, 0), (10, 0), (10, 10), (0, 0)])

    def test_decode_utf8(self):
        nome = "Rua Sílvia - Jaú - São Paulo"
        data = _tile("roads", 4096, [(2, {"name": nome}, [[(0, 0), (5, 5)]])])
        self.assertEqual(mvt.decode(data)["roads"][1][0][1]["name"], nome)

    def test_dados_gzip_ou_nao(self):
        d = _tile("roads", 4096, [(2, {"kind": "x"}, [[(0, 0), (5, 5)]])])
        self.assertEqual(mvt.descomprimir(gzip.compress(d)), d)
        self.assertEqual(mvt.descomprimir(d), d)


class TestTiles(unittest.TestCase):
    def test_tile_masp(self):
        self.assertEqual(tiles.lonlat_para_tile(-46.6559, -23.5614, 17), (48549, 74366))
        self.assertEqual(tiles.lonlat_para_tile(-46.6559, -23.5614, 12), (1517, 2323))

    def test_area_grande_sp_z12(self):
        xs, ys = tiles.tiles_da_area((-47.21, -24.06, -46.18, -23.18), 12)
        self.assertEqual((xs.start, xs.stop - 1, ys.start, ys.stop - 1), (1510, 1522, 2319, 2330))

    def test_total_grande_sp(self):
        total = 0
        for z in range(12, 18):
            xs, ys = tiles.tiles_da_area((-47.21, -24.06, -46.18, -23.18), z)
            total += len(xs) * len(ys)
        self.assertEqual(total, 176586)

    def test_rgb565_be(self):
        img = Image.new("RGB", (256, 256), (0, 0, 0))
        img.putpixel((0, 0), (255, 0, 0))
        img.putpixel((1, 0), (0, 255, 0))
        img.putpixel((2, 0), (0, 0, 255))
        data = tiles.rgb565_be(img)
        self.assertEqual(len(data), 131072)
        self.assertEqual(data[0:6], b"\xf8\x00\x07\xe0\x00\x1f")

    def test_rgb565_ida_e_volta(self):
        img = Image.new("RGB", (256, 256), (248, 252, 248))
        img.putpixel((10, 20), (0, 252, 0))
        volta = tiles.de_rgb565_be(tiles.rgb565_be(img))
        self.assertEqual(volta.getpixel((0, 0)), (248, 252, 248))
        self.assertEqual(volta.getpixel((10, 20)), (0, 252, 0))

    def test_feito_so_com_tamanho_certo(self):
        with tempfile.TemporaryDirectory() as d:
            ok, curto = os.path.join(d, "ok.565"), os.path.join(d, "curto.565")
            with open(ok, "wb") as f:
                f.write(b"\0" * 131072)
            with open(curto, "wb") as f:
                f.write(b"\0" * 100)
            self.assertTrue(tiles.feito(ok))
            self.assertFalse(tiles.feito(curto))
            self.assertFalse(tiles.feito(os.path.join(d, "nao.565")))

    def test_grava_atomico_sem_tmp(self):
        with tempfile.TemporaryDirectory() as d:
            c = tiles.caminho(d, 17, 48549, 74366)
            with open(os.path.join(d, "velho.565.tmp"), "wb") as f:
                f.write(b"\0" * 131072)
            self.assertFalse(tiles.feito(os.path.join(d, "velho.565")))
            tiles.gravar_atomico(c, b"\1" * 131072)
            self.assertTrue(tiles.feito(c))
            self.assertEqual(c, os.path.join(d, "mapa", "17", "48549", "74366.565"))
            self.assertEqual([n for n in os.listdir(os.path.dirname(c)) if n.endswith(".tmp")], [])


class TestRender(unittest.TestCase):
    def setUp(self):
        from mapa import render
        self.render = render
        self.fonte = render.fonte_padrao()

    def test_fontes_origem(self):
        r = self.render
        self.assertEqual(len(r.fontes_origem(12, 377, 580)), 16)
        self.assertEqual(r.fontes_origem(17, 12137, 18591), [(15, 12137, 18591)])
        self.assertEqual(len(r.fontes_origem(16, 6043, 9276)), 4)
        self.assertIn((15, 12087, 18553), r.fontes_origem(16, 6043, 9276))

    def test_render_sem_dados_da_fundo(self):
        quads = self.render.desenhar_meta(14, 1511, 2319, lambda z, x, y: None, self.fonte)
        self.assertEqual(len(quads), 16)
        self.assertEqual({(x, y) for x, y, _ in quads},
                         {(1511 * 4 + i, 2319 * 4 + j) for i in range(4) for j in range(4)})
        for _, _, img in quads:
            self.assertEqual(img.size, (256, 256))
            self.assertEqual(img.getcolors(), [(65536, self.render.ESTILO["fundo"])])

    def test_render_avenida_cor(self):
        data = _tile("roads", 4096, [(2, {"kind": "major_road"}, [[(0, 2048), (4096, 2048)]])])
        quads = self.render.desenhar_meta(17, 12137, 18591,
                                          lambda z, x, y: data if (z, x, y) == (15, 12137, 18591) else None,
                                          self.fonte)
        por_xy = {(x, y): img for x, y, img in quads}
        img = por_xy[(12137 * 4, 18591 * 4 + 2)]  # linha em y=512 do metatile = topo do 3o quadrado
        self.assertEqual(img.getpixel((100, 0)), self.render.ESTILO["avenida"])
        self.assertEqual(img.getpixel((100, 100)), self.render.ESTILO["fundo"])

    def test_rotulo_prioridade(self):
        aceitos = self.render.escolher_rotulos([(1, "Rua A", (10, 10, 60, 20)), (2, "Avenida B", (40, 12, 120, 22))],
                                               1024, 1024)
        self.assertEqual(aceitos, [1])

    def test_rotulo_na_borda_descartado(self):
        self.assertEqual(self.render.escolher_rotulos([(2, "Avenida", (1000, 10, 1040, 20))], 1024, 1024), [])

    def test_rotulo_nome_repetido(self):
        aceitos = self.render.escolher_rotulos([(1, "Rua A", (10, 10, 60, 20)), (1, "Rua A", (300, 300, 350, 310))],
                                               1024, 1024)
        self.assertEqual(aceitos, [0])


BAIRRO = (-46.672, -23.578, -46.635, -23.552)  # entorno da Av. Paulista


class TestGerar(unittest.TestCase):
    def setUp(self):
        from mapa import gerar_mapa
        self.g = gerar_mapa

    def test_metatiles_cobrem_area(self):
        metas = self.g.metatiles((-47.21, -24.06, -46.18, -23.18), 12)
        self.assertEqual({mx for mx, _ in metas}, {377, 378, 379, 380})
        self.assertEqual({my for _, my in metas}, {579, 580, 581, 582})
        self.assertEqual(len(metas), 16)

    def test_gerar_pula_feitos(self):
        xs, ys = tiles.tiles_da_area(BAIRRO, 14)
        n = len(xs) * len(ys)
        with tempfile.TemporaryDirectory() as d:
            r1 = self.g.gerar(None, d, [14], BAIRRO, 1, ler=lambda z, x, y: None)
            self.assertEqual((r1["gravados"], r1["pulados"]), (n, 0))
            r2 = self.g.gerar(None, d, [14], BAIRRO, 1, ler=lambda z, x, y: None)
            self.assertEqual((r2["gravados"], r2["pulados"]), (0, n))

    def test_gerar_so_dentro_da_area(self):
        xs, ys = tiles.tiles_da_area(BAIRRO, 16)
        with tempfile.TemporaryDirectory() as d:
            self.g.gerar(None, d, [16], BAIRRO, 1, ler=lambda z, x, y: None)
            base = os.path.join(d, "mapa", "16")
            for x in os.listdir(base):
                self.assertIn(int(x), xs)
                for y in os.listdir(os.path.join(base, x)):
                    self.assertIn(int(y.split(".")[0]), ys)

    def test_compor_vista_le_565(self):
        with tempfile.TemporaryDirectory() as d:
            img = Image.new("RGB", (256, 256), (0, 252, 0))
            tiles.gravar_atomico(tiles.caminho(d, 17, 48549, 74366), tiles.rgb565_be(img))
            vista = self.g.compor_vista(d, -46.6559, -23.5614, 17)
            self.assertEqual(vista.size, (320, 240))
            self.assertEqual(vista.getpixel((160, 120)), (0, 252, 0))
            self.assertEqual(vista.getpixel((0, 0)), (0, 0, 0))  # quadrado vizinho ausente: preto


if __name__ == "__main__":
    unittest.main()
