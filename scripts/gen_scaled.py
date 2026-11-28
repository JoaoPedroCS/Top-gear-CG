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
SIGN_WIDTHS = (17, 8)                 # 22 (near) e 12 (far) já existem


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


def roadline(light: bool) -> Image.Image:
    """Tabela de meias-linhas de pista: a linha `hw` contém (da direita p/ esquerda)
    meia faixa central, asfalto, zebra e grama (opaca até 124 px do centro).
    O renderer copia só a linha necessária e a desenha 2x (normal + espelhada)."""
    grass = (36, 152, 48) if light else (24, 124, 36)
    road = (112, 112, 124) if light else (92, 92, 104)
    curb = (244, 244, 244) if light else (224, 36, 36)
    paint = (248, 248, 224)   # mesma cor de stripe_white.png
    im = Image.new("RGBA", (ROADLINE_W, ROADLINE_ROWS), (0, 0, 0, 0))
    px = im.load()
    for hw in range(ROADLINE_ROWS):
        cw = (hw >> 3) + 1
        half_stripe = ((hw >> 5) + 1) if light else 0
        for i in range(ROADLINE_W):
            x = ROADLINE_W - 1 - i          # i = distância ao centro da pista
            if i < half_stripe and hw >= 4:
                c = paint
            elif i < hw:
                c = road
            elif i < hw + cw:
                c = curb
            else:
                c = grass
            px[x, hw] = c + (255,)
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


def main() -> None:
    made = []
    checker().save(SPR / "checker_line.png")
    made.append("checker_line.png")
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
    sign = Image.open(SPR / "sign_near.png")
    for w in SIGN_WIDTHS:
        name = f"sign_w{w}.png"
        scaled(sign, w).save(SPR / name)
        made.append(name)
    print("\n".join(made))


if __name__ == "__main__":
    main()
