#!/usr/bin/env python3
"""Textos que são imagens, em português: rótulos do HUD, balões do piloto e a
folha de acentos usada por draw_text() no render.c.

Gera lbl_lap.png, lbl_gear.png, bubble_*.png e font_accents.png.
Uso: python3 scripts/gen_labels.py
"""
from PIL import Image

from gen_font import G, OUTLINE, SPRITES, glyph

WHITE = (248, 248, 248, 255)
BLACK = (16, 16, 24, 255)

# Acentos 4x2 (linhas 1..2 de uma célula 8x4), na mesma ordem usada no render.c
ACCENTS = (
    ("...##", "..##."),      # agudo  (')
    (".##.#", "#.##."),      # til    (~)
    ("..#..", ".#.#."),      # circunflexo (^)
)
BUBBLE_EXTRA = {"?": "01110 10001 00001 00110 00100 00000 00100"}
# nome do arquivo -> linhas ('\'' = agudo sobre a próxima letra)
BUBBLES = {
    "bubble_go": ("VAMOS", "L'A!"),
    "bubble_way": ("SAI DA", "FRENTE!"),
    "bubble_heck": ("QUE", "ISSO?!"),
    "bubble_faster": ("MAIS", "R'APIDO!"),
}


def word(text: str) -> Image.Image:
    """Texto com a fonte colorida do HUD (avanço de 7 px)."""
    im = Image.new("RGBA", (7 * len(text) + 1, 9), (0, 0, 0, 0))
    for i, ch in enumerate(text):
        im.alpha_composite(glyph(ch), (7 * i, 0))
    return im


def accents() -> Image.Image:
    sheet = Image.new("RGBA", (8, 4 * len(ACCENTS)), (0, 0, 0, 0))
    yellow = (255, 240, 48, 255)
    for n, rows in enumerate(ACCENTS):
        on = {(x + 1, y + 1) for y, r in enumerate(rows) for x, v in enumerate(r) if v == "#"}
        for x, y in on:
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    if (x + dx, y + dy) not in on:
                        sheet.putpixel((x + dx, 4 * n + y + dy), OUTLINE)
        for x, y in on:
            sheet.putpixel((x, 4 * n + y), yellow)
    return sheet


def bubble(lines) -> Image.Image:
    widths = [len(s.replace("'", "")) * 6 - 1 for s in lines]
    w, h = max(widths) + 6, 21
    im = Image.new("RGBA", (w, h + 3), (0, 0, 0, 0))
    for y in range(h):
        for x in range(w):
            corner = (x in (0, w - 1)) and (y in (0, h - 1))
            if corner:
                continue
            edge = x in (0, w - 1) or y in (0, h - 1) or ((x in (1, w - 2)) and (y in (1, h - 2)))
            im.putpixel((x, y), BLACK if edge else WHITE)
    for k in range(3):                      # rabinho do balão
        for x in range(10, 14 - k):
            im.putpixel((x, h - 1 + k), BLACK if x in (10, 13 - k) else WHITE)
    for n, (text, tw) in enumerate(zip(lines, widths)):
        x0, y0 = (w - tw) // 2, 3 + n * 9
        i, acute = 0, False
        for ch in text:
            if ch == "'":
                acute = True
                continue
            if ch != " ":
                rows = {**G, **BUBBLE_EXTRA}[ch].split()
                for y, row in enumerate(rows):
                    for x, v in enumerate(row):
                        if v == "1":
                            im.putpixel((x0 + 6 * i + x, y0 + y), BLACK)
                if acute:
                    for x, y in ((3, -2), (2, -1)):
                        im.putpixel((x0 + 6 * i + x, y0 + y), BLACK)
            acute = False
            i += 1
    return im


def main() -> None:
    made = {"lbl_lap": word("VOLTA"), "lbl_gear": word("M"), "font_accents": accents()}
    for name, lines in BUBBLES.items():
        made[name] = bubble(lines)
    for name, im in made.items():
        im.save(SPRITES / f"{name}.png")
        print(name, im.size)


if __name__ == "__main__":
    main()
