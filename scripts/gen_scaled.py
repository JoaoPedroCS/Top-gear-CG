#!/usr/bin/env python3
"""Gera tamanhos intermediários (pré-escalados) dos sprites de carro, árvore e placa.

O DRV32/PPU não escala sprites em hardware; para que rivais e objetos cresçam de
forma suave conforme se aproximam, o renderer escolhe, em cada quadro, o tamanho
pré-calculado mais próximo da largura projetada.

Uso: python3 scripts/gen_scaled.py   (reescreve os PNGs em assets/sprites/)
"""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SPR = ROOT / "assets" / "sprites"

CAR_WIDTHS = (41, 28, 15, 11, 7)      # 48 (_s), 34 (_mid) e 20 (_far) já existem
TREE_WIDTHS = (20, 10, 6)             # 26 (near) e 14 (far) já existem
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

FOG_RGB = (148, 172, 196)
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


def blend_fog(c: tuple[int, int, int], t: float) -> tuple[int, int, int]:
    if t <= 0.0:
        return c
    return (
        round(c[0] + (FOG_RGB[0] - c[0]) * t),
        round(c[1] + (FOG_RGB[1] - c[1]) * t),
        round(c[2] + (FOG_RGB[2] - c[2]) * t),
    )


def roadline(light: bool) -> Image.Image:
    """Tabela de meias-linhas de pista: a linha `hw` contém (da direita p/ esquerda)
    meia faixa central, asfalto com textura/marcas de pneu, borda contínua, zebra 3D
    e grama com sombra e névoa de profundidade (opaca até 124 px do centro).
    O renderer copia só a linha necessária e a desenha 2x (normal + espelhada)."""
    grass_base   = (36, 152, 48) if light else (24, 124, 36)
    grass_shadow = (18, 96, 26)  if light else (12, 76, 20)
    road_base    = (112, 112, 124) if light else (92, 92, 104)
    road_hi      = (120, 120, 132) if light else (100, 100, 112)
    road_lo      = (102, 102, 114) if light else (82, 82, 94)
    road_tire    = (96, 96, 108)   if light else (78, 78, 90)
    curb_hi      = (252, 252, 252) if light else (244, 64, 56)
    curb_mid     = (238, 238, 242) if light else (224, 36, 36)
    curb_sh      = (176, 176, 188) if light else (156, 20, 24)
    paint_center = (248, 248, 224)   # mesma cor de stripe_white.png
    paint_edge   = (236, 236, 224) if light else (208, 208, 204)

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
                c = grass_base
            px[x, hw] = blend_fog(c, t) + (255,)
    assert len({p[:3] for p in im.getdata()}) <= 255
    return im


def grass_fog() -> Image.Image:
    """Faixas de grama externa com névoa para r=3..33 (5 faixas x 2 fases x 4 linhas)."""
    band_factors = (0.11, 0.24, 0.40, 0.56, 0.72)
    im = Image.new("RGBA", (ROADLINE_W, 40), (0, 0, 0, 0))
    px = im.load()
    for b, t in enumerate(band_factors):
        for phase in (0, 1):
            grass_base = (36, 152, 48) if phase == 0 else (24, 124, 36)
            col = blend_fog(grass_base, t) + (255,)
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
    grass_fog().save(SPR / "grass_fog.png")
    made.append("grass_fog.png")
    for light in (True, False):
        name = "roadline_light.png" if light else "roadline_dark.png"
        roadline(light).save(SPR / name)
        made.append(name)
    for car in ("red", "white", "purple", "blue"):
        src = Image.open(SPR / f"car_{car}_s.png")
        for w in CAR_WIDTHS:
            name = f"car_{car}_w{w}.png"
            scaled(src, w).save(SPR / name)
            made.append(name)
    tree = Image.open(SPR / "tree_near.png")
    for w in TREE_WIDTHS:
        name = f"tree_w{w}.png"
        scaled(tree, w).save(SPR / name)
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
