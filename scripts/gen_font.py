#!/usr/bin/env python3
"""Fonte pixel-art original A-Z (célula 8x9), no mesmo estilo dos dígitos do HUD:
miolo com degradê amarelo -> vermelho e contorno escuro de 1 px.

Gera assets/sprites/font_a.png (A-N) e font_b.png (O-Z . ! : - +).
Uso: python3 scripts/gen_font.py
"""
from pathlib import Path

from PIL import Image

SPRITES = Path(__file__).resolve().parent.parent / "assets" / "sprites"
OUTLINE = (12, 12, 20, 255)
ROWS = [(255, 240, 48), (255, 240, 48), (255, 160, 16), (255, 160, 16),
        (255, 160, 16), (232, 48, 16), (232, 48, 16)]

# 5 colunas x 7 linhas por glifo
G = {
    "A": "01110 10001 10001 11111 10001 10001 10001",
    "B": "11110 10001 10001 11110 10001 10001 11110",
    "C": "01110 10001 10000 10000 10000 10001 01110",
    "D": "11110 10001 10001 10001 10001 10001 11110",
    "E": "11111 10000 10000 11110 10000 10000 11111",
    "F": "11111 10000 10000 11110 10000 10000 10000",
    "G": "01110 10001 10000 10111 10001 10001 01111",
    "H": "10001 10001 10001 11111 10001 10001 10001",
    "I": "11111 00100 00100 00100 00100 00100 11111",
    "J": "00111 00010 00010 00010 00010 10010 01100",
    "K": "10001 10010 10100 11000 10100 10010 10001",
    "L": "10000 10000 10000 10000 10000 10000 11111",
    "M": "10001 11011 10101 10101 10001 10001 10001",
    "N": "10001 11001 11001 10101 10011 10011 10001",
    "O": "01110 10001 10001 10001 10001 10001 01110",
    "P": "11110 10001 10001 11110 10000 10000 10000",
    "Q": "01110 10001 10001 10001 10101 10010 01101",
    "R": "11110 10001 10001 11110 10100 10010 10001",
    "S": "01111 10000 10000 01110 00001 00001 11110",
    "T": "11111 00100 00100 00100 00100 00100 00100",
    "U": "10001 10001 10001 10001 10001 10001 01110",
    "V": "10001 10001 10001 10001 10001 01010 00100",
    "W": "10001 10001 10001 10101 10101 11011 10001",
    "X": "10001 10001 01010 00100 01010 10001 10001",
    "Y": "10001 10001 01010 00100 00100 00100 00100",
    "Z": "11111 00001 00010 00100 01000 10000 11111",
    ".": "00000 00000 00000 00000 00000 01100 01100",
    "!": "00100 00100 00100 00100 00100 00000 00100",
}


def glyph(ch: str) -> Image.Image:
    im = Image.new("RGBA", (8, 9), (0, 0, 0, 0))
    on = {(x + 1, y + 1) for y, row in enumerate(G[ch].split()) for x, v in enumerate(row) if v == "1"}
    for x, y in on:
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                if (x + dx, y + dy) not in on:
                    im.putpixel((x + dx, y + dy), OUTLINE)
    for x, y in on:
        im.putpixel((x, y), ROWS[y - 1] + (255,))
    return im


def main() -> None:
    # Um único par de folhas: A-N e O-Z + pontuação (14 glifos x 9 linhas = 126).
    for name, chars in (("font_a.png", "ABCDEFGHIJKLMN"), ("font_b.png", "OPQRSTUVWXYZ.!")):
        sheet = Image.new("RGBA", (8, 9 * len(chars)), (0, 0, 0, 0))
        for i, ch in enumerate(chars):
            sheet.paste(glyph(ch), (0, 9 * i))
        sheet.save(SPRITES / name)
        print(name, sheet.size)


if __name__ == "__main__":
    main()
