"""Grava os apps (launcher, Bruce, Ghost ESP, Marauder) nas particoes do multi-boot.

Os enderecos vem do partitions.csv. Se a tabela de particoes mudar, grave antes o launcher pelo
PlatformIO (`pio run -t upload`), que tambem grava bootloader, tabela e otadata.

Uso:
    python tools/flash_firmwares.py --port COM5 --bruce bruce.bin --marauder marauder.bin
    python tools/flash_firmwares.py --port COM5 --ghost ghost.bin --dry-run
    python tools/flash_firmwares.py --port COM5 --voltar bruce     (grava a versao anterior)
    python tools/flash_firmwares.py --port COM5 --manual --bruce bruce.bin   (botoes BOOT e RST)

Cada arquivo gravado com sucesso fica em firmwares/bin/gravados (as 3 ultimas versoes).

Antes de gravar, le a tabela de particoes da placa e confere com o partitions.csv: se o endereco
ou o tamanho de uma particao escolhida for diferente, nao grava (grave o launcher pelo PlatformIO
primeiro). --sem-conferir pula essa conferencia; com --manual ela nao e feita.

Aceita imagem "merged" (bootloader+particoes+app num arquivo so): extrai o app sozinho.
Recusa arquivo que nao e imagem ESP, que e de outro chip, ou maior que a particao.
"""
import argparse
import datetime
import glob
import os
import re
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ESP32S3_CHIP_ID = 9
APP_DESC_MAGIC = 0xABCD5432  # esp_app_desc_t.magic_word
GRAVADOS = os.path.join(ROOT, "firmwares", "bin", "gravados")
MANTER = 3  # versoes guardadas de cada firmware
PASSO_A_PASSO = """
A placa precisa entrar em modo de gravacao:
  1. Segure o botao BOOT.
  2. Aperte e solte o botao RST.
  3. Solte o BOOT.
"""
SLOTS = [("launcher", "app0"), ("bruce", "app1"), ("ghost", "app2"), ("marauder", "app3")]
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


TABELA_OFFSET, TABELA_TAMANHO = 0x8000, 0xC00


def parse_table_bin(data):
    """Tabela de particoes binaria (como esta na flash) -> {label: (offset, size)}."""
    parts = {}
    for i in range(0, len(data) - 31, 32):
        entry = data[i:i + 32]
        if entry[:2] != b"\xaa\x50":
            break
        off, size = struct.unpack_from("<II", entry, 4)
        label = entry[12:28].split(b"\0", 1)[0].decode("ascii", "replace")
        parts[label] = (off, size)
    return parts


def diferencas_tabela(parts, placa, labels):
    """Linhas descrevendo as particoes de 'labels' que a placa nao tem como no partitions.csv."""
    difs = []
    for label in labels:
        if placa.get(label) != parts[label]:
            tem = "0x%X, %d bytes" % placa[label] if label in placa else "nao existe"
            difs.append("%s: partitions.csv 0x%X, %d bytes; na placa %s"
                        % ((label,) + parts[label] + (tem,)))
    return difs


def ler_tabela(base, rodar=subprocess.call):
    """Le a tabela de particoes da placa com o esptool. None = nao conseguiu ler."""
    with tempfile.TemporaryDirectory(prefix="multiboot_tab_") as d:
        saida = os.path.join(d, "tabela.bin")
        try:
            rc = rodar(base + ["read_flash", "0x%X" % TABELA_OFFSET, "0x%X" % TABELA_TAMANHO, saida])
            if rc != 0:
                return None
            with open(saida, "rb") as f:
                return f.read()
        except OSError:
            return None


def build_write_args(parts, files):
    """files = {'bruce': caminho, ...} -> ['0x190000', caminho, ...] na ordem das particoes."""
    args = []
    for name, label in SLOTS:
        if name in files:
            args += ["0x%X" % parts[label][0], files[name]]
    return args


def copias(pasta, nome):
    """Copias guardadas do firmware, da mais antiga para a mais nova."""
    if not os.path.isdir(pasta):
        return []
    padrao = re.compile(re.escape(nome) + r"-\d{8}-\d{6}\.bin")
    return [os.path.join(pasta, f) for f in sorted(os.listdir(pasta)) if padrao.fullmatch(f)]


def guardar(pasta, nome, dados, quando):
    """Guarda uma copia e apaga as que passam de MANTER. Falso = igual a ultima."""
    atuais = copias(pasta, nome)
    if atuais:
        with open(atuais[-1], "rb") as f:
            if f.read() == dados:
                return False
    os.makedirs(pasta, exist_ok=True)
    with open(os.path.join(pasta, "%s-%s.bin" % (nome, quando.strftime("%Y%m%d-%H%M%S"))), "wb") as f:
        f.write(dados)
    for velha in copias(pasta, nome)[:-MANTER]:
        os.remove(velha)
    return True


def anterior(pasta, nome):
    """Penultima copia, ou None."""
    atuais = copias(pasta, nome)
    return atuais[-2] if len(atuais) > 1 else None


def gravar(cmd, manual, perguntar, rodar=subprocess.call):
    """Roda o esptool. Falhou: explica o modo manual e, num terminal, tenta mais uma vez.

    perguntar: espera o usuario (Enter); None = sem terminal, nao espera."""
    i = cmd.index("write_flash")
    cmd_manual = cmd[:i] + ["--before", "no_reset"] + cmd[i:]
    if manual:
        print(PASSO_A_PASSO)
        if perguntar:
            perguntar()
        return rodar(cmd_manual)
    rc = rodar(cmd)
    if rc == 0:
        return 0
    print("\nA gravacao falhou. Confira se a porta esta certa e se nenhum outro programa a usa.")
    print(PASSO_A_PASSO)
    if not perguntar:
        return rc
    perguntar()
    return rodar(cmd_manual)


def esperar_enter():
    input("Depois aperte Enter aqui... ")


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
    ap.add_argument("--voltar", choices=[n for n, _ in SLOTS], help="grava a versao anterior deste firmware")
    ap.add_argument("--manual", action="store_true", help="a placa nao entra sozinha em gravacao (BOOT + RST)")
    ap.add_argument("--partitions", default=os.path.join(ROOT, "partitions.csv"))
    ap.add_argument("--dry-run", action="store_true", help="so confere e mostra o comando")
    ap.add_argument("--sem-conferir", action="store_true",
                    help="nao le a tabela de particoes da placa antes de gravar")
    a = ap.parse_args(argv)

    with open(a.partitions, encoding="utf-8") as f:
        parts = parse_partitions(f.read())

    chosen = {name: getattr(a, name) for name, _ in SLOTS if getattr(a, name)}
    if a.voltar:
        if a.voltar in chosen:
            ap.error("use --voltar %s ou --%s, nao os dois" % (a.voltar, a.voltar))
        velha = anterior(GRAVADOS, a.voltar)
        if not velha:
            raise SystemExit("nao ha versao anterior guardada de %s" % a.voltar)
        chosen[a.voltar] = velha
    if not chosen:
        ap.error("informe pelo menos um de --launcher, --bruce, --ghost, --marauder, --voltar")

    with tempfile.TemporaryDirectory(prefix="multiboot_") as tmpdir:  # apagado ao sair
        files, apps = {}, {}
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
            apps[name] = app

        base = find_esptool() if not a.dry_run else ["esptool"]
        base += ["--chip", "esp32s3", "--port", a.port, "--baud", a.baud]
        cmd = base + ["write_flash"] + build_write_args(parts, files)
        print(" ".join(cmd))
        if a.dry_run:
            return 0
        # A placa pode estar com uma tabela antiga: o esptool gravaria "com sucesso" num
        # endereco que o bootloader dela nao usa.
        if not a.sem_conferir and not a.manual:
            tabela = ler_tabela(base)
            if tabela is None:
                print("aviso: nao foi possivel ler a tabela de particoes da placa; gravando sem conferir")
            else:
                difs = diferencas_tabela(parts, parse_table_bin(tabela),
                                         [label for name, label in SLOTS if name in files])
                if difs:
                    raise SystemExit("A tabela de particoes da placa e diferente do partitions.csv:\n  "
                                     + "\n  ".join(difs)
                                     + "\nGrave o launcher pelo PlatformIO primeiro (pio run -t upload): ele grava"
                                       " a tabela nova.\nNada foi gravado.")
        rc = gravar(cmd, a.manual, esperar_enter if sys.stdin and sys.stdin.isatty() else None)
        if rc == 0:
            agora = datetime.datetime.now()
            for name, app in apps.items():
                try:
                    guardar(GRAVADOS, name, app, agora)
                except OSError as e:
                    print("aviso: gravou, mas nao guardou a copia de %s: %s" % (name, e))
        return rc


if __name__ == "__main__":
    sys.exit(main())
