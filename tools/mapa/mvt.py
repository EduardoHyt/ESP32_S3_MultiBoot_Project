"""Decodificador minimo de Mapbox Vector Tile (MVT): o suficiente para desenhar o mapa.

decode(bytes) -> {camada: (extent, [(tipo_geom, props, aneis)])}
tipo_geom: 1 ponto, 2 linha, 3 poligono. Aneis em coordenadas do tile (0..extent);
ClosePath repete o 1o ponto no fim do anel.
"""
import gzip
import struct


def descomprimir(data):
    """gunzip se os dados vierem em gzip (1f 8b); senao devolve igual."""
    return gzip.decompress(data) if data[:2] == b"\x1f\x8b" else data


def _varint(b, i):
    r = s = 0
    while True:
        c = b[i]
        i += 1
        r |= (c & 0x7F) << s
        s += 7
        if c < 0x80:
            return r, i


def _campos(b):
    i = 0
    while i < len(b):
        chave, i = _varint(b, i)
        num, tipo = chave >> 3, chave & 7
        if tipo == 0:
            v, i = _varint(b, i)
        elif tipo == 2:
            n, i = _varint(b, i)
            v = b[i:i + n]
            i += n
        elif tipo == 5:
            v = b[i:i + 4]
            i += 4
        elif tipo == 1:
            v = b[i:i + 8]
            i += 8
        else:
            raise ValueError("tipo de campo protobuf %d" % tipo)
        yield num, v


def _empacotado(b):
    out, i = [], 0
    while i < len(b):
        v, i = _varint(b, i)
        out.append(v)
    return out


def _zigzag(v):
    return (v >> 1) ^ -(v & 1)


def _valor(b):
    for num, v in _campos(b):
        if num == 1:
            return bytes(v).decode("utf-8", "replace")
        if num == 2:
            return struct.unpack("<f", v)[0]
        if num == 3:
            return struct.unpack("<d", v)[0]
        if num in (4, 5):
            return v
        if num == 6:
            return _zigzag(v)
        if num == 7:
            return bool(v)
    return None


def _geometria(geom):
    aneis, atual, x, y, i = [], [], 0, 0, 0
    while i < len(geom):
        cmd, cont = geom[i] & 7, geom[i] >> 3
        i += 1
        if cmd == 7:  # ClosePath
            if atual:
                atual.append(atual[0])
            continue
        for _ in range(cont):
            x += _zigzag(geom[i])
            y += _zigzag(geom[i + 1])
            i += 2
            if cmd == 1:  # MoveTo
                if atual:
                    aneis.append(atual)
                atual = [(x, y)]
            else:  # LineTo
                atual.append((x, y))
    if atual:
        aneis.append(atual)
    return aneis


def decode(data):
    camadas = {}
    for num, lb in _campos(data):
        if num != 3:
            continue
        nome, feats, chaves, valores, extent = "", [], [], [], 4096
        for g, v in _campos(lb):
            if g == 1:
                nome = bytes(v).decode("utf-8", "replace")
            elif g == 2:
                feats.append(v)
            elif g == 3:
                chaves.append(bytes(v).decode("utf-8", "replace"))
            elif g == 4:
                valores.append(_valor(v))
            elif g == 5:
                extent = v
        saida = []
        for fb in feats:
            tags, tipo, geom = [], 0, []
            for g, v in _campos(fb):
                if g == 2:
                    tags = _empacotado(v)
                elif g == 3:
                    tipo = v
                elif g == 4:
                    geom = _empacotado(v)
            props = {chaves[tags[k]]: valores[tags[k + 1]] for k in range(0, len(tags) - 1, 2)}
            saida.append((tipo, props, _geometria(geom)))
        camadas[nome] = (extent, saida)
    return camadas
