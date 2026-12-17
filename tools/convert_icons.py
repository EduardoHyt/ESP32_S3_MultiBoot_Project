#!/usr/bin/env python3
"""
Conversor de Ícones (PNG/JPG -> C Array RGB565) para ESP32-S3 TFT_eSPI
Uso:
    pip install pillow
    python convert_icons.py bruce.png ghost.png marauder.png geomap.png
"""
import sys
import os
from PIL import Image

TARGET_W = 96
TARGET_H = 82

def rgb888_to_rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)

def convert_image(img_path, out_file):
    img = Image.open(img_path).convert("RGBA")
    img = img.resize((TARGET_W, TARGET_H), Image.Resampling.LANCZOS)
    name = os.path.splitext(os.path.basename(img_path))[0].lower().replace("-", "_").replace(" ", "_")

    out_file.write(f"// {img_path} ({TARGET_W}x{TARGET_H})\n")
    out_file.write(f"const uint16_t {name}_icon[{TARGET_W * TARGET_H}] PROGMEM = {{\n    ")

    pixels = []
    for y in range(TARGET_H):
        for x in range(TARGET_W):
            r, g, b, a = img.getpixel((x, y))
            if a < 128:
                # Transparente -> 0x0000 (Chroma Key)
                pixels.append("0x0000")
            else:
                val = rgb888_to_rgb565(r, g, b)
                if val == 0x0000:
                    val = 0x0001 # Evita que preto puro da arte fique transparente
                pixels.append(f"0x{val:04X}")

    for i, p in enumerate(pixels):
        out_file.write(p + ", ")
        if (i + 1) % 16 == 0:
            out_file.write("\n    ")

    out_file.write("\n};\n\n")
    print(f"[OK] Convertido: {img_path} -> {name}_icon")

if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Uso: python convert_icons.py <imagem1.png> <imagem2.png> ...")
        sys.exit(1)

    # Ao lado do projeto, de onde quer que o script seja chamado
    header_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "include", "custom_icons.h")
    with open(header_path, "w", encoding="utf-8") as f:
        f.write("#ifndef CUSTOM_ICONS_H\n#define CUSTOM_ICONS_H\n\n#include <Arduino.h>\n\n")
        for path in sys.argv[1:]:
            if os.path.exists(path):
                convert_image(path, f)
            else:
                print(f"[ERRO] Arquivo nao encontrado: {path}")
        f.write("#endif // CUSTOM_ICONS_H\n")
    print(f"Arquivo gerado com sucesso: {header_path}")
