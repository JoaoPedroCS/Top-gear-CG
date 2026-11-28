#!/usr/bin/env python3
"""Gera tamanhos intermediários (pré-escalados) dos sprites de carro, árvore e placa.

O DRV32/PPU não escala sprites em hardware; para que rivais e objetos cresçam de
forma suave conforme se aproximam, o renderer escolhe, em cada quadro, o tamanho
pré-calculado mais próximo da largura projetada.

Uso: python3 scripts/gen_scaled.py   (reescreve os PNGs em assets/sprites/)
"""
from pathlib import Path
from PIL import Image

from themes import SUFFIXES, TERRAIN, hashed

ROOT = Path(__file__).resolve().parent.parent
SPR = ROOT / "assets" / "sprites"

CAR_WIDTHS = (41, 28, 15, 11, 7)      # 48 (_s), 34 (_mid) e 20 (_far) já existem
# tamanhos exatos (iguais em todos os países: o render calcula os endereços)
TREE_TIERS = (("w20", 20, 28), ("far", 14, 20), ("w10", 10, 14), ("w6", 6, 8))
SIGN_WIDTHS = (17, 12, 8)             # 22 (near) + 12 (far) + intermediários


def scaled(src: Image.Image, w: int) -> Image.Image:
    h = max(1, round(src.height * w / src.width))
    rgba = src.convert("RGBA")
    # Pré-multiplica alfa para não "sangrar" a cor transparente nas bordas.
    pre = Image.new("RGBA", rgba.size)
    pix = [(r * a // 255, g * a // 255, b * a // 255, a) for r, g, b, a in rgba.getdata()]
    pre.putdata(pix)
    small = pre.resize((w, h), Image.Resampling.BOX)
    out = []
    for r, g, b, a in small.getdata():
        if a < 110:
            out.append((0, 0, 0, 0))
        else:
            out.append((min(255, r * 255 // a), min(255, g * 255 // a), min(255, b * 255 // a), 255))
    res = Image.new("RGBA", (w, h))
    res.putdata(out)
    # Remapeia para as cores originais do sprite (pixel art limpa, sem tons novos).
    src_cols = sorted({p[:3] for p in rgba.getdata() if p[3] >= 128})[:256]
    pal_img = Image.new("P", (1, 1))
    flat = [v for c in src_cols for v in c]
    pal_img.putpalette(flat + flat[:3] * (256 - len(src_cols)))
    mapped = res.convert("RGB").quantize(palette=pal_img, dither=Image.Dither.NONE).convert("RGBA")
    mapped.putalpha(res.getchannel("A"))
    return mapped


ROADLINE_W = 124   # múltiplo de 4: cada linha começa alinhada a uma palavra da SDRAM
ROADLINE_ROWS = 112

# (hw_max_inclusive, fog_factor) ordered from farthest (horizon) to nearest fog band:
#   r=3..5   <=> hw=3..5    -> t=0.72
#   r=6..9   <=> hw=6..10   -> t=0.56
#   r=10..15 <=> hw=11..16  -> t=0.40
#   r=16..23 <=> hw=18..25  -> t=0.24
#   r=24..33 <=> hw=27..37  -> t=0.11
#   r>=34    <=> hw>=38     -> t=0.00 (clear foreground)
FOG_HW_BANDS = (
    (5,  0.72),
    (10, 0.56),
    (17, 0.40),
    (26, 0.24),
    (37, 0.11),
)


def fog_factor(hw: int) -> float:
    for hw_max, t in FOG_HW_BANDS:
        if hw <= hw_max:
            return t
    return 0.0


def blend_fog(c: tuple[int, int, int], t: float, fog) -> tuple[int, int, int]:
    if t <= 0.0:
        return c
    return (
        round(c[0] + (fog[0] - c[0]) * t),
        round(c[1] + (fog[1] - c[1]) * t),
        round(c[2] + (fog[2] - c[2]) * t),
    )


def tuft(base, theme, i: int, row: int, bright: bool = True):
    """Grão do chão: pontos esparsos (tufos, pedras, flores) sobre a cor base."""
    # discretos: o bloco de grama se repete a cada 4 linhas e pontos fortes
    # desenhariam colunas
    def soft(c, t):
        return tuple(round(b + (v - b) * t) for b, v in zip(base, c))

    h = hashed(i // 3, row, 5)
    if h % 13 == 0:
        return soft(theme["speck"][0 if (h >> 8) % 2 else 1], 0.45)
    if bright and hashed(i, row, 6) % 211 == 0:
        return soft(theme["speck"][2], 0.7)
    return base


def tinted(c, tint):
    return tuple(max(0, min(255, v + d)) for v, d in zip(c, tint))


def roadline(light: bool, theme) -> Image.Image:
    """Tabela de meias-linhas de pista: a linha `hw` contém (da direita p/ esquerda)
    meia faixa central, asfalto com textura/marcas de pneu, borda contínua, zebra 3D
    e grama com sombra e névoa de profundidade (opaca até 124 px do centro).
    O renderer copia só a linha necessária e a desenha 2x (normal + espelhada)."""
    grass_base   = theme["light"] if light else theme["dark"]
    grass_shadow = theme["shadow"]
    tint = theme["road_tint"]
    road_base    = (112, 112, 124) if light else (92, 92, 104)
    road_hi      = (120, 120, 132) if light else (100, 100, 112)
    road_lo      = (102, 102, 114) if light else (82, 82, 94)
    road_tire    = (96, 96, 108)   if light else (78, 78, 90)
    curb_hi      = (252, 252, 252) if light else (244, 64, 56)
    curb_mid     = (238, 238, 242) if light else (224, 36, 36)
    curb_sh      = (176, 176, 188) if light else (156, 20, 24)
    paint_center = (248, 248, 224)   # mesma cor de stripe_white.png
    paint_edge   = (236, 236, 224) if light else (208, 208, 204)
    road_base, road_hi, road_lo, road_tire = (
        tinted(c, tint) for c in (road_base, road_hi, road_lo, road_tire))

    im = Image.new("RGBA", (ROADLINE_W, ROADLINE_ROWS), (0, 0, 0, 0))
    px = im.load()
    for hw in range(ROADLINE_ROWS):
        t = fog_factor(hw)
        cw = (hw >> 3) + 1
        half_stripe = ((hw >> 5) + 1) if light else 0
        edge_w = max(1, hw >> 5)
        edge_inset = (hw >> 5) if hw >= 20 else 0
        edge_outer = hw - edge_inset
        curb_sh_w = max(1, cw >> 2)
        grass_sh_w = max(1, cw >> 2) if hw >= 18 else 0
        for i in range(ROADLINE_W):
            x = ROADLINE_W - 1 - i          # i = distância ao centro da pista
            if i < half_stripe and hw >= 4:
                c = paint_center
            elif i < hw:
                if hw >= 10 and (edge_outer - edge_w) <= i < edge_outer:
                    c = paint_edge
                else:
                    u64 = (i * 64) // hw
                    if hw >= 16 and ((18 <= u64 <= 24) or (38 <= u64 <= 44)):
                        c = road_tire
                    elif hw >= 18:
                        ub = (i * 28) // hw
                        h = (ub * 37 + (hw >> 1) * 17 + (11 if light else 0)) & 7
                        c = road_hi if h == 0 else (road_lo if h == 1 else road_base)
                    else:
                        c = road_base
            elif i < hw + cw:
                ci = i - hw
                if cw >= 4 and ci == 0:
                    c = curb_hi
                elif cw >= 4 and ci >= cw - curb_sh_w:
                    c = curb_sh
                else:
                    c = curb_mid
            elif i < hw + cw + grass_sh_w:
                c = grass_shadow
            else:
                c = tuft(grass_base, theme, i, hw) if hw >= 38 else grass_base
            px[x, hw] = blend_fog(c, t, theme["fog"]) + (255,)
    assert len({p[:3] for p in im.getdata()}) <= 255
    return im


def grass(light: bool, theme) -> Image.Image:
    """Chão do primeiro plano, fora das linhas de pista (127x4). Sem pontos
    vivos (pétalas, flores): o bloco se repete e eles viravam colunas."""
    base = theme["light"] if light else theme["dark"]
    im = Image.new("RGBA", (127, 4))
    for y in range(4):
        for x in range(127):
            im.putpixel((x, y), tuft(base, theme, x, y + (0 if light else 9), bright=False) + (255,))
    return im


def grass_fog(theme) -> Image.Image:
    """Faixas de grama externa com névoa para r=3..33 (5 faixas x 2 fases x 4 linhas)."""
    band_factors = (0.11, 0.24, 0.40, 0.56, 0.72)
    im = Image.new("RGBA", (ROADLINE_W, 40), (0, 0, 0, 0))
    px = im.load()
    for b, t in enumerate(band_factors):
        for phase in (0, 1):
            grass_base = theme["light"] if phase == 0 else theme["dark"]
            col = blend_fog(grass_base, t, theme["fog"]) + (255,)
            slot = b * 2 + phase
            for row in range(slot * 4, slot * 4 + 4):
                for x in range(ROADLINE_W):
                    px[x, row] = col
    assert len({p[:3] for p in im.getdata()}) <= 255
    return im


def checker() -> Image.Image:
    """Tabela da linha de chegada quadriculada (meia pista, espelhada no render).
    Linhas 0..55: fase A para hw = 2*k; linhas 56..111: fase B (quadrados trocados)."""
    white, dark = (248, 248, 224), (40, 40, 48)
    half = ROADLINE_ROWS // 2
    im = Image.new("RGBA", (ROADLINE_W, ROADLINE_ROWS), (0, 0, 0, 0))
    px = im.load()
    for phase in (0, 1):
        for k in range(half):
            hw = k * 2
            seg = min(16, max(2, hw >> 3))
            for i in range(min(ROADLINE_W, hw)):
                sq = (i // seg + phase) & 1
                px[ROADLINE_W - 1 - i, phase * half + k] = (white if sq else dark) + (255,)
    return im


ARROW_ROWS = (
    "......##......",
    ".......###....",
    "........###...",
    ".###########..",
    ".###########..",
    "........###...",
    ".......###....",
    "......##......",
)

PIT_FACE = (            # "BOX" e a seta para a via dos boxes
    "..............",
    ".##..###.#.#..",
    ".#.#.#.#.#.#..",
    ".##..#.#..#...",
    ".#.#.#.#.#.#..",
    ".##..###.#.#..",
    "..............",
    ".........#....",
    "..#########...",
    ".........#....",
)


def _sign_base(border2: tuple[int, int, int], fill: tuple[int, int, int]) -> Image.Image:
    dark = (24, 24, 32, 255)
    yellow = (248, 208, 32, 255)
    pole = (160, 160, 176, 255)
    im = Image.new("RGBA", (22, 26), (0, 0, 0, 0))
    px = im.load()
    for y in range(16):
        for x in range(22):
            if y in (0, 15) or x in (0, 21):
                px[x, y] = dark
            elif y in (1, 14) or x in (1, 20):
                px[x, y] = yellow
            elif y in (2, 3, 12, 13) or x in (2, 3, 18, 19):
                px[x, y] = border2 + (255,)
            else:
                px[x, y] = fill + (255,)
    for y in range(16, 26):
        px[10, y] = dark
        px[11, y] = pole
        px[12, y] = dark
    return im


def make_curve_sign() -> Image.Image:
    im = _sign_base((224, 32, 32), (248, 248, 248))
    px = im.load()
    for dy, row in enumerate(ARROW_ROWS):
        for dx, ch in enumerate(row):
            if ch == "#":
                px[4 + dx, 4 + dy] = (24, 24, 32, 255)
    return im


def make_pit_sign() -> Image.Image:
    im = _sign_base((24, 88, 208), (24, 88, 208))
    px = im.load()
    for dy, row in enumerate(PIT_FACE):
        for dx, ch in enumerate(row):
            if ch == "#":
                px[4 + dx, 3 + dy] = (248, 248, 248, 255)
    return im


def main() -> None:
    made = []
    checker().save(SPR / "checker_line.png")
    made.append("checker_line.png")
    for suffix, theme in zip(SUFFIXES, TERRAIN):
        for name, im in (("grass_fog", grass_fog(theme)),
                         ("roadline_light", roadline(True, theme)),
                         ("roadline_dark", roadline(False, theme)),
                         ("grass_light", grass(True, theme)),
                         ("grass_dark", grass(False, theme))):
            im.save(SPR / f"{name}{suffix}.png")
            made.append(f"{name}{suffix}.png")
    for car in ("red", "white", "purple", "blue"):
        src = Image.open(SPR / f"car_{car}_s.png")
        for w in CAR_WIDTHS:
            name = f"car_{car}_w{w}.png"
            scaled(src, w).save(SPR / name)
            made.append(name)
    for suffix in SUFFIXES:
        tree = Image.open(SPR / f"tree_near{suffix}.png")
        for tier, w, h in TREE_TIERS:
            name = f"tree_{tier}{suffix}.png"
            small = scaled(tree, w)
            canvas = Image.new("RGBA", (w, h), (0, 0, 0, 0))
            canvas.paste(small, (0, h - small.height))
            canvas.save(SPR / name)
            made.append(name)
    sign = make_curve_sign()
    sign.save(SPR / "sign_near.png")
    made.append("sign_near.png")
    for w in SIGN_WIDTHS:
        name = "sign_far.png" if w == 12 else f"sign_w{w}.png"
        scaled(sign, w).save(SPR / name)
        made.append(name)
    pit = make_pit_sign()
    pit.save(SPR / "sign_pit.png")
    made.append("sign_pit.png")
    scaled(pit, 12).save(SPR / "sign_pit_far.png")
    made.append("sign_pit_far.png")
    print("\n".join(made))


if __name__ == "__main__":
    main()
