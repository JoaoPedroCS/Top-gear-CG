#!/usr/bin/env python3
"""Cenário por país: horizontes com céu em degradê, nuvens/estrelas e uma camada
distante; árvores típicas; sombra sob os carros.

Nada aqui muda o tamanho de um sprite: como a PPU cobra pelo tamanho copiado, o
visual novo não custa tempo de quadro.

Os horizontes originais ficam em assets/sources/ (fonte); as saídas vão para
assets/sprites/. Rodar antes de gen_scaled.py (que reduz os carros).
Uso: python3 scripts/gen_art.py && python3 scripts/gen_scaled.py
"""
import math
from pathlib import Path

from PIL import Image

from themes import SKY, SUFFIXES, hashed

ROOT = Path(__file__).resolve().parent.parent
SPR = ROOT / "assets" / "sprites"
SOURCES = ROOT / "assets" / "sources"

TILE_W, TILE_H = 126, 32
BAYER = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))
COUNTRIES = ("usa", "bra", "jpn", "ita")


def mix(a, b, t):
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))


def sky_pixel(sky, x, y):
    """Degradê com dithering: a linha 0 é exatamente a cor chapada do céu."""
    t = max(0.0, (y - 1) / (TILE_H - 7)) ** 1.35
    steps = 9
    level = min(steps, int(min(1.0, t) * steps + BAYER[y & 3][x & 3] / 16.0))
    return mix(sky["top"], sky["haze"], level / steps)


def put_cloud(px, sky, cx, cy, w):
    """Nuvem chata de pixel art: gomos em cima, base reta e sombreada."""
    lobes = ((-w // 3, 0, w // 3, 2), (0, -2, w // 3 + 1, 3), (w // 3, 0, w // 3, 2))
    pts = set()
    for ox, oy, rx, ry in lobes:
        for y in range(-ry, 1):
            for x in range(-rx, rx + 1):
                if (x / max(1, rx)) ** 2 + (y / max(1, ry)) ** 2 <= 1.0:
                    pts.add((cx + ox + x, cy + oy + y))
    for x in range(cx - w // 2, cx + w // 2 + 1):
        pts.add((x, cy + 1))
    for x, y in pts:
        if 0 <= x < TILE_W and 1 <= y < TILE_H:
            px[x, y] = sky["cloud_sh" if y >= cy else "cloud"]


def ridge(x, base, waves):
    """Altura de uma serra periódica em 126 px (as bordas dos ladrilhos casam)."""
    return base - sum(a * math.sin(2 * math.pi * (k * x / TILE_W) + p) for a, k, p in waves)


def far_layer(px, country, tile):
    """Camada distante, atrás do desenho original."""
    if country == "usa":                       # mesas avermelhadas
        mesas = {0: ((12, 30, 9), (86, 22, 13)), 1: ((50, 36, 11),),
                 2: ((20, 24, 7), (96, 20, 12)), 3: ((70, 40, 10),)}[tile]
        for x0, w, top in mesas:
            for x in range(x0 - 7, x0 + w + 7):
                edge = max(0, x0 - x, x - (x0 + w - 1))
                for y in range(top + edge * 2, TILE_H):
                    if 0 <= x < TILE_W:
                        c = (190, 118, 108) if x < x0 + w * 2 // 3 else (164, 96, 100)
                        px[x, y] = mix(c, (214, 150, 128), 0.55 if (y % 5) == 0 else 0.0)
        return
    if country == "jpn":
        if tile == 0:                          # Monte Fuji
            for y in range(4, TILE_H):
                half = 4 + (y - 4) * 2 + ((y - 4) ** 2) // 18
                for x in range(63 - half, 63 + half + 1):
                    if 0 <= x < TILE_W:
                        snow = y < 11 + (hashed(x // 3, 7) % 3)
                        right = x > 63
                        px[x, y] = ((208, 190, 236) if right else (244, 236, 255)) if snow else \
                                   ((74, 52, 126) if right else (100, 74, 154))
        return
    base, waves, color = {
        "bra": (19, ((4, 1, 0.6), (3, 3, 2.1)), (96, 150, 190)),
        "ita": (18, ((3, 1, 2.4), (2, 2, 0.3)), (150, 138, 188)),
    }[country]
    for x in range(TILE_W):
        top = int(ridge(x, base, waves))
        for y in range(max(0, top), TILE_H):
            px[x, y] = mix(color, (255, 255, 255), 0.18) if y == top else color


# ===== Marcos (ladrilhos 4..7) =====
def rect(px, x0, y0, x1, y1, c):
    for y in range(max(0, y0), min(TILE_H, y1)):
        for x in range(max(0, x0), min(TILE_W, x1)):
            px[x, y] = c


def rock_arch(px):                          # EUA: arco de pedra
    for y in range(9, TILE_H):
        for x in range(34, 92):
            inside = ((x - 63) / 17) ** 2 + ((y - 33) / 17) ** 2 < 1
            dome = ((x - 63) / 29) ** 2 + ((y - 33) / 24) ** 2 <= 1
            if dome and not inside:
                c = (186, 96, 66) if x < 66 else (150, 74, 58)
                px[x, y] = mix(c, (226, 150, 104), 0.5) if y % 4 == 0 else c


def water_tower(px):                        # EUA: caixa d'água
    rect(px, 56, 8, 72, 18, (150, 98, 70)); rect(px, 66, 8, 72, 18, (112, 70, 54))
    for k in range(4):
        rect(px, 57 + 2 * k, 7 - k, 71 - 2 * k, 8 - k, (92, 56, 46))
    for y in range(18, TILE_H):
        for x in (58, 64, 70):
            px[x, y] = (92, 56, 46)
        px[58 + (y % 12), y] = (92, 56, 46)


def statue(px, src):                        # Brasil: o Cristo no alto do morro
    top, x = min((y, x) for x in range(8, TILE_W - 8) for y in range(TILE_H)
                 if src.getpixel((x, y))[3] >= 128)
    white, shade = (244, 244, 236), (168, 176, 190)
    base = max(top + 1, 11)
    rect(px, x - 2, base - 1, x + 3, base + 1, shade)
    rect(px, x - 1, base - 8, x + 2, base - 1, white)
    rect(px, x - 6, base - 7, x + 7, base - 6, white)
    rect(px, x - 1, base - 10, x + 2, base - 8, white)
    rect(px, x + 1, base - 6, x + 2, base - 1, shade)


def cable_car(px):                          # Brasil: bondinho
    for x in range(10, 116):
        y = 6 + (x - 10) * 7 // 106
        px[x, y] = (46, 52, 66)
    rect(px, 58, 10, 69, 16, (224, 60, 44)); rect(px, 60, 11, 67, 13, (214, 236, 252))
    rect(px, 63, 8, 64, 10, (46, 52, 66))


def tokyo_tower(px):                        # Japão: torre de Tóquio
    for y in range(1, TILE_H):
        half = 1 + (y * y) // 90
        c = (238, 70, 40) if (y // 5) % 2 == 0 else (244, 244, 244)
        for x in (63 - half, 63 + half):
            px[x, y] = c
        if y % 4 == 0 or y in (12, 13, 22):
            rect(px, 63 - half, y, 64 + half, y + 1, c)
        else:
            px[63 - half + (y % 4) * half // 2, y] = c
    rect(px, 63, 0, 64, 6, (244, 244, 244))


def torii(px):                              # Japão: portal torii
    red, dark = (222, 52, 40), (140, 24, 30)
    rect(px, 44, 12, 84, 15, red); rect(px, 42, 10, 86, 12, (28, 20, 34))
    rect(px, 48, 19, 80, 21, red)
    for x in (51, 73):
        rect(px, x, 15, x + 4, TILE_H, red); rect(px, x + 3, 15, x + 4, TILE_H, dark)


def dome(px):                               # Itália: cúpula
    stone, shade, roof = (226, 206, 170), (176, 150, 128), (112, 150, 160)
    rect(px, 46, 20, 82, TILE_H, stone); rect(px, 70, 20, 82, TILE_H, shade)
    for x in range(49, 80, 5):
        rect(px, x, 22, x + 2, 29, (92, 74, 76))
    for y in range(8, 20):
        half = int(14 * math.sqrt(max(0.0, 1 - ((19 - y) / 12) ** 2)))
        rect(px, 64 - half, y, 64 + half, y + 1, roof)
        rect(px, 64 + half // 3, y, 64 + half, y + 1, (80, 112, 128))
        px[64 - half // 2, y] = (190, 214, 214)
    rect(px, 62, 4, 66, 8, stone); rect(px, 63, 1, 64, 4, (240, 200, 80))


def leaning_tower(px):                      # Itália: torre inclinada
    for y in range(4, TILE_H):
        x0 = 56 + (TILE_H - y) // 5
        rect(px, x0, y, x0 + 11, y + 1, (240, 232, 214))
        rect(px, x0 + 8, y, x0 + 11, y + 1, (190, 176, 164))
        if (y - 4) % 5 == 0:
            rect(px, x0 - 1, y, x0 + 12, y + 1, (160, 140, 130))
        elif (y - 4) % 5 in (2, 3):
            for k in (2, 5, 8):
                px[x0 + k, y] = (112, 92, 92)


# ladrilho novo -> (original espelhado, marco). Espelhar na ordem inversa (3..0)
# deixa as emendas perfeitas.
NEW_TILES = {
    "usa": ((3, None), (2, rock_arch), (1, None), (0, water_tower)),
    "bra": ((3, statue), (2, None), (1, cable_car), (0, None)),
    "jpn": ((3, None), (2, tokyo_tower), (1, None), (0, torii)),
    "ita": ((3, None), (2, dome), (1, None), (2, leaning_tower)),   # sem 2o Coliseu
}


def horizon(country_i: int, tile: int) -> Image.Image:
    country = COUNTRIES[country_i]
    sky = SKY[country_i]
    source, landmark = tile, None
    if tile >= 4:
        source, landmark = NEW_TILES[country][tile - 4]
    src = Image.open(SOURCES / f"hz_{country}_{source}.png").convert("RGBA")
    if tile >= 4:
        src = src.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
    out = Image.new("RGB", (TILE_W, TILE_H))
    px = out.load()
    for y in range(TILE_H):
        for x in range(TILE_W):
            px[x, y] = sky_pixel(sky, x, y)
    if country == "jpn":
        for n in range(26):                    # estrelas
            x, y = hashed(n, tile, 1) % TILE_W, 1 + hashed(n, tile, 2) % 15
            px[x, y] = (255, 255, 255) if n % 4 == 0 else (150, 160, 240)
        if tile == 2:                          # lua crescente
            for y in range(-5, 6):
                for x in range(-5, 6):
                    if x * x + y * y <= 25 and (x - 3) ** 2 + (y + 2) ** 2 > 20:
                        px[96 + x, 8 + y] = (255, 244, 200)
        else:
            put_cloud(px, sky, 20 + 31 * tile, 9, 22)
    else:
        cx = 18 + (hashed(tile, country_i) % 30)
        put_cloud(px, sky, cx, 6, 20)
        put_cloud(px, sky, cx + 58, 10, 14)
    far_layer(px, country, tile if tile < 4 else (tile - 3) & 3)
    for y in range(TILE_H):                    # desenho original por cima
        for x in range(TILE_W):
            r, g, b, a = src.getpixel((x, y))
            if a >= 128:
                px[x, y] = (r, g, b)
    if landmark is statue:
        statue(px, src)
    elif landmark:
        landmark(px)
    assert len(set(out.getdata())) <= 255, f"hz_{country}_{tile}: cores demais"
    return out.convert("RGBA")


# ===== Árvores (26x36) =====
TW, TH = 26, 36
LINE = (18, 28, 24, 255)


def outline(im):
    px = im.load()
    solid = {(x, y) for y in range(TH) for x in range(TW) if px[x, y][3]}
    for x, y in solid:
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            nx, ny = x + dx, y + dy
            if not (0 <= nx < TW and 0 <= ny < TH) or (nx, ny) not in solid:
                r, g, b, _ = px[x, y]
                px[x, y] = (r * 2 // 5, g * 2 // 5, b * 2 // 5, 255)
                break
    return im


def blob(px, cx, cy, rx, ry, shades, seed):
    """Copa arredondada, iluminada de cima à esquerda, com textura de folhas."""
    for y in range(max(0, cy - ry), min(TH, cy + ry + 1)):
        for x in range(max(0, cx - rx), min(TW, cx + rx + 1)):
            dx, dy = (x - cx) / rx, (y - cy) / ry
            if dx * dx + dy * dy <= 1.0:
                light = -(dx * 0.6 + dy * 0.8) + ((hashed(x, y, seed) % 100) - 50) / 110
                k = 0 if light > 0.45 else 1 if light > -0.15 else 2
                px[x, y] = shades[k] + (255,)


def trunk(px, x0, x1, y0, y1, colors):
    for y in range(y0, y1):
        for x in range(x0, x1):
            px[x, y] = colors[0 if x < (x0 + x1) // 2 else 1] + (255,)


def cactus():
    im = Image.new("RGBA", (TW, TH), (0, 0, 0, 0))
    px = im.load()
    green = ((112, 188, 84), (62, 140, 66), (32, 96, 54))

    def pipe(x0, x1, y0, y1):
        for y in range(y0, y1):
            for x in range(x0, x1):
                if y == y0 and x in (x0, x1 - 1):
                    continue
                k = 0 if x - x0 < (x1 - x0) // 3 else 1 if x - x0 < (x1 - x0) * 3 // 4 else 2
                if (x - x0) % 3 == 2:
                    k = min(2, k + 1)
                px[x, y] = green[k] + (255,)

    pipe(10, 17, 1, 36)
    pipe(2, 7, 9, 22); pipe(5, 11, 18, 23)
    pipe(19, 24, 5, 18); pipe(16, 21, 14, 19)
    for x, y in ((11, 2), (14, 2), (3, 10), (21, 6)):
        px[x, y] = (244, 116, 150, 255)        # flores
    return outline(im)


def palm():
    im = Image.new("RGBA", (TW, TH), (0, 0, 0, 0))
    px = im.load()
    for y in range(11, 36):
        bend = int(((36 - y) / 25) ** 2 * 4)
        for x in range(10 + bend, 14 + bend):
            ring = (y % 3) == 0
            c = (178, 130, 74) if x < 12 + bend else (128, 88, 50)
            if ring:
                c = (96, 66, 40)
            px[x, y] = c + (255,)
    crown = (16, 10)
    leaves = (((-15, 2), -7), ((-12, -7), -6), ((-4, -10), -3), ((5, -9), -4),
              ((9, -4), -6), ((9, 6), -6), ((-9, 9), -6))
    for n, ((ex, ey), lift) in enumerate(leaves):
        for i in range(25):
            t = i / 24
            x = crown[0] + ex * t
            y = crown[1] + ey * t + lift * 4 * t * (1 - t)
            wide = 1 + int(3 * math.sin(math.pi * min(0.95, t)))
            for d in range(wide):
                xi, yi = int(round(x)), int(round(y)) + d
                if 0 <= xi < TW and 0 <= yi < TH:
                    c = (104, 204, 60) if d == 0 else ((40, 152, 52) if n % 2 else (30, 128, 48))
                    px[xi, yi] = c + (255,)
    for x, y in ((14, 11), (17, 12), (15, 13)):
        for dx, dy in ((0, 0), (1, 0), (0, 1), (1, 1)):
            px[x + dx, y + dy] = (150, 96, 36, 255)
    return outline(im)


def sakura():
    im = Image.new("RGBA", (TW, TH), (0, 0, 0, 0))
    px = im.load()
    bark = ((110, 74, 84), (72, 48, 62))
    trunk(px, 11, 15, 20, 36, bark)
    for i in range(7):
        trunk(px, 11 - i, 13 - i, 22 - i, 23 - i, bark)
        trunk(px, 14 + i, 16 + i, 21 - i, 22 - i, bark)
    pink = ((255, 216, 236), (244, 152, 196), (188, 90, 158))
    for n, (cx, cy, rx, ry) in enumerate(((7, 14, 7, 6), (19, 14, 7, 6), (13, 8, 9, 8),
                                          (10, 19, 6, 4), (18, 19, 5, 4))):
        blob(px, cx, cy, rx, ry, pink, n)
    for x, y in ((2, 25), (22, 27), (6, 31), (20, 33)):
        px[x, y] = (255, 190, 220, 255)        # pétalas caindo
    return outline(im)


def cypress():
    im = Image.new("RGBA", (TW, TH), (0, 0, 0, 0))
    px = im.load()
    trunk(px, 11, 15, 30, 36, ((150, 104, 60), (104, 70, 40)))
    green = ((92, 144, 62), (46, 102, 50), (24, 68, 40))
    for y in range(0, 32):
        t = y / 31
        half = 7.6 * math.sin(math.pi * min(0.86, 0.04 + t * 0.82)) ** 0.9
        for x in range(TW):
            d = (x + 0.5 - 13)
            if abs(d) <= half + ((hashed(x, y, 9) % 3) - 1) * 0.6:
                light = -d / max(1.0, half) + ((hashed(x // 2, y // 2, 4) % 100) - 50) / 80
                k = 0 if light > 0.4 else 1 if light > -0.3 else 2
                px[x, y] = green[k] + (255,)
    return outline(im)


TREES = (cactus, palm, sakura, cypress)


# ===== Sombra sob os carros =====
SHADOW = (22, 22, 30, 255)
CAR_BASE_POSES = ("s", "mid", "far", "l1", "r1", "l2", "r2")


def car_shadow(im: Image.Image) -> Image.Image:
    """Preenche o vão entre as rodas (sem aumentar o sprite). Idempotente."""
    im = im.convert("RGBA")
    px = im.load()
    depth = max(1, im.height // 9)
    band = range(im.height - depth - 3, im.height)
    xs = [x for y in band if y >= 0 for x in range(im.width) if px[x, y][3] >= 128]
    if not xs:
        return im
    left, right = min(xs) + 1, max(xs) - 1
    for y in range(im.height - depth, im.height):
        inset = 1 if y == im.height - 1 else 0
        for x in range(left + inset, right + 1 - inset):
            if px[x, y][3] < 128:
                px[x, y] = SHADOW
    return im


def main() -> None:
    for c, country in enumerate(COUNTRIES):
        for tile in range(8):
            horizon(c, tile).save(SPR / f"hz_{country}_{tile}.png")
    for make, suffix in zip(TREES, SUFFIXES):
        make().save(SPR / f"tree_near{suffix}.png")
    for car in ("red", "white", "purple", "blue"):
        for pose in CAR_BASE_POSES:
            path = SPR / f"car_{car}_{pose}.png"
            car_shadow(Image.open(path)).save(path)
    print("horizontes, árvores e sombras gerados")


if __name__ == "__main__":
    main()
