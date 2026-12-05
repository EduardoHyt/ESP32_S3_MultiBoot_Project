"""Projecao Web Mercator, faixas de tiles, RGB565 (big-endian, ordem do fio SPI do ILI9341)
e gravacao segura dos quadrados <saida>/mapa/<z>/<x>/<y>.565 (256x256, 131072 bytes)."""
import math
import os

TAM = 256
BYTES_TILE = TAM * TAM * 2  # 131072


def lonlat_para_pixel(lon, lat, z):
    n = TAM * 2 ** z
    s = math.sin(math.radians(lat))
    x = (lon + 180.0) / 360.0 * n
    y = (0.5 - math.log((1 + s) / (1 - s)) / (4 * math.pi)) * n
    return x, y


def lonlat_para_tile(lon, lat, z):
    x, y = lonlat_para_pixel(lon, lat, z)
    return int(x // TAM), int(y // TAM)


def tiles_da_area(bbox, z):
    """bbox = (lon_min, lat_min, lon_max, lat_max) -> (faixa de x, faixa de y), inclusivas."""
    lon0, lat0, lon1, lat1 = bbox
    x0, y0 = lonlat_para_tile(lon0, lat1, z)  # canto superior esquerdo
    x1, y1 = lonlat_para_tile(lon1, lat0, z)  # canto inferior direito
    return range(x0, x1 + 1), range(y0, y1 + 1)


def rgb565_be(img):
    """Imagem RGB -> bytes RGB565, byte alto primeiro. Feito com operacoes do Pillow por banda
    (os bits de cada soma nao se sobrepoem, entao somar = OU): sem laco por pixel."""
    from PIL import Image, ImageChops
    r, g, b = img.convert("RGB").split()
    alto = ImageChops.add(r.point(lambda v: v & 0xF8), g.point(lambda v: v >> 5))
    baixo = ImageChops.add(g.point(lambda v: (v & 0x1C) << 3), b.point(lambda v: v >> 3))
    return Image.merge("LA", (alto, baixo)).tobytes()


def de_rgb565_be(data, w=TAM, h=TAM):
    """Inverso de rgb565_be (para conferir os quadrados gravados)."""
    from PIL import Image
    px = []
    for i in range(0, w * h * 2, 2):
        v = (data[i] << 8) | data[i + 1]
        px.append(((v >> 11) << 3, ((v >> 5) & 0x3F) << 2, (v & 0x1F) << 3))
    img = Image.new("RGB", (w, h))
    img.putdata(px)
    return img


def caminho(saida, z, x, y):
    return os.path.join(saida, "mapa", str(z), str(x), "%d.565" % y)


def feito(c):
    """Ja gerado: existe e tem exatamente o tamanho de um quadrado (arquivo cortado nao conta)."""
    try:
        return os.path.getsize(c) == BYTES_TILE
    except OSError:
        return False


def gravar_atomico(c, data):
    os.makedirs(os.path.dirname(c), exist_ok=True)
    tmp = c + ".tmp"
    with open(tmp, "wb") as f:
        f.write(data)
    os.replace(tmp, c)
