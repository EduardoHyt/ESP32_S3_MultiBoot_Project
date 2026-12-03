"""Grava os firmwares (Bruce, Ghost ESP, Marauder) nas particoes do multi-boot.

O launcher continua sendo gravado pelo PlatformIO (`pio run -t upload`), que tambem grava
bootloader, tabela de particoes e otadata. Este script so grava os apps nas particoes
app1/app2/app3, com os enderecos lidos do partitions.csv do projeto.

Uso:
    python tools/flash_firmwares.py --port COM5 --bruce bruce.bin --marauder marauder.bin
    python tools/flash_firmwares.py --port COM5 --ghost ghost.bin --dry-run

Aceita imagem "merged" (bootloader+particoes+app num arquivo so): extrai o app sozinho.
Recusa arquivo que nao e imagem ESP, que e de outro chip, ou maior que a particao.
"""
import argparse
import glob
import os
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ESP32S3_CHIP_ID = 9
APP_DESC_MAGIC = 0xABCD5432  # esp_app_desc_t.magic_word
SLOTS = [("bruce", "app1"), ("ghost", "app2"), ("marauder", "app3")]
CHIP_NAMES = {0: "ESP32", 2: "ESP32-S2", 5: "ESP32-C3", 9: "ESP32-S3", 12: "ESP32-C2", 13: "ESP32-C6"}


def parse_partitions(text):
    """partitions.csv -> {label: (offset, size)}"""
    parts = {}
    for line in text.splitlines():
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        cols = [c.strip() for c in line.split(",")]
        if len(cols) < 5:
            continue
        parts[cols[0]] = (int(cols[3], 0), int(cols[4], 0))
    return parts


def image_size(data):
    """Tamanho real de uma imagem de app ESP (segmentos + checksum alinhado + SHA opcional)."""
    if len(data) < 24 or data[0] != 0xE9:
        raise ValueError("arquivo nao e uma imagem de app ESP (primeiro byte deveria ser 0xE9)")
    pos = 24
    for _ in range(data[1]):
        if pos + 8 > len(data):
            raise ValueError("imagem cortada (segmento incompleto)")
        seg_len = struct.unpack_from("<I", data, pos + 4)[0]
        pos += 8 + seg_len
    pos = (pos // 16 + 1) * 16  # padding ate o byte de checksum, alinhado a 16
    if data[23] == 1:
        pos += 32  # SHA-256 anexado
    if pos > len(data):
        raise ValueError("imagem cortada (menor que o indicado no cabecalho)")
    return pos


def _merged_app_slice(data):
    """Se data for imagem merged (tabela de particoes em 0x8000), devolve o app; senao None."""
    if len(data) < 0x8000 + 32 or data[0x8000:0x8002] != b"\xaa\x50":
        return None
    for i in range(0x8000, 0x9000, 32):
        entry = data[i:i + 32]
        if entry[:2] != b"\xaa\x50":
            break
        ptype, subtype, off, size = struct.unpack_from("<BBII", entry, 2)
        # primeiro app (factory 0x00 ou ota_0 0x10)
        if ptype == 0 and subtype in (0x00, 0x10) and off < len(data):
            region = data[off:off + size]
            return region[:image_size(region)]
    # Tem tabela de particoes mas nenhum app: gravar o arquivo inteiro poria o bootloader na particao.
    raise ValueError("imagem merged sem nenhum app (factory/ota_0) na tabela de particoes")


def extract_app(data):
    app = _merged_app_slice(data)
    return app if app is not None else data


def check_image(data, part_size):
    if len(data) < 24 or data[0] != 0xE9:
        raise ValueError("arquivo nao e uma imagem de app ESP (primeiro byte deveria ser 0xE9)")
    chip = struct.unpack_from("<H", data, 12)[0]
    if chip != ESP32S3_CHIP_ID:
        raise ValueError("imagem compilada para o chip %s, mas a placa e ESP32-S3"
                         % CHIP_NAMES.get(chip, "id %d" % chip))
    # Um app ESP tem o descritor (magic 0xABCD5432) no inicio do 1o segmento (offset 32).
    # Um bootloader.bin tambem comeca com 0xE9 e e do mesmo chip, mas nao tem esse descritor.
    if len(data) < 36 or struct.unpack_from("<I", data, 32)[0] != APP_DESC_MAGIC:
        raise ValueError("nao e uma imagem de app (sem o descritor de app): parece bootloader ou tabela de particoes")
    if len(data) > part_size:
        raise ValueError("imagem (%d bytes) maior que a particao (%d bytes)" % (len(data), part_size))


def build_write_args(parts, files):
    """files = {'bruce': caminho, ...} -> ['0x190000', caminho, ...] na ordem app1, app2, app3."""
    args = []
    for name, label in SLOTS:
        if name in files:
            args += ["0x%X" % parts[label][0], files[name]]
    return args


def find_esptool():
    """Comando base do esptool: modulo instalado ou o do PlatformIO."""
    try:
        import esptool  # noqa: F401
        return [sys.executable, "-m", "esptool"]
    except ImportError:
        pass
    home = os.environ.get("PLATFORMIO_CORE_DIR", os.path.join(os.path.expanduser("~"), ".platformio"))
    for path in glob.glob(os.path.join(home, "packages", "tool-esptoolpy*", "esptool.py")):
        return [sys.executable, path]
    raise SystemExit("esptool nao encontrado: instale (pip install esptool) ou rode um build do PlatformIO antes")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", required=True, help="porta serial, ex. COM5")
    ap.add_argument("--baud", default="921600")
    for name, label in SLOTS:
        ap.add_argument("--" + name, help=".bin para a particao %s" % label)
    ap.add_argument("--partitions", default=os.path.join(ROOT, "partitions.csv"))
    ap.add_argument("--dry-run", action="store_true", help="so confere e mostra o comando")
    a = ap.parse_args(argv)

    with open(a.partitions, encoding="utf-8") as f:
        parts = parse_partitions(f.read())

    chosen = {name: getattr(a, name) for name, _ in SLOTS if getattr(a, name)}
    if not chosen:
        ap.error("informe pelo menos um de --bruce, --ghost, --marauder")

    with tempfile.TemporaryDirectory(prefix="multiboot_") as tmpdir:  # apagado ao sair
        files = {}
        for name, label in SLOTS:
            if name not in chosen:
                continue
            with open(chosen[name], "rb") as f:
                raw = f.read()
            try:
                app = extract_app(raw)
                check_image(app, parts[label][1])
            except ValueError as e:
                raise SystemExit("%s (%s): %s" % (name, chosen[name], e))
            note = " (extraido de imagem merged)" if app is not raw and app != raw else ""
            print("%-9s -> %s @ 0x%X  %d bytes%s" % (name, label, parts[label][0], len(app), note))
            out = os.path.join(tmpdir, name + ".bin")
            with open(out, "wb") as f:
                f.write(app)
            files[name] = out

        cmd = find_esptool() if not a.dry_run else ["esptool"]
        cmd += ["--chip", "esp32s3", "--port", a.port, "--baud", a.baud, "write_flash"]
        cmd += build_write_args(parts, files)
        print(" ".join(cmd))
        if a.dry_run:
            return 0
        return subprocess.call(cmd)


if __name__ == "__main__":
    sys.exit(main())
