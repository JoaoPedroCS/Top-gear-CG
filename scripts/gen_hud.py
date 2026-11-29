#!/usr/bin/env python3
"""Gera sprites do HUD no estilo Top Gear 2 e os minimapas das 4 pistas.

Gera em assets/sprites/:
  - hud_speedo_0.png (64x120, níveis 0..7) e hud_speedo_1.png (64x120, níveis 8..15)
  - hud_gears.png    (64x50, marchas 1..5 com AUTO)
  - hud_fuel.png     (64x117, níveis 0..12 horizontal E..F)
  - bigdig_0..9.png  (12x12 cada, empacotados em atlas_bigdig.png pelo gen_atlas.py)
  - map_usa/bra/jpn/ita.png (56x30 cada, empacotados em atlas_maps.png)
  - hud_dots.png     (8x30, 4 cores de rivais + 2 fases do marcador do jogador)

E gera src/track_maps.h com a tabela de posições (x, y) de cada pista.
Uso: python3 scripts/gen_hud.py
"""
from __future__ import annotations

import math
import re
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SPRITES = ROOT / "assets" / "sprites"
TRACK_C = ROOT / "src" / "track.c"
MAPS_H = ROOT / "src" / "track_maps.h"

OUTLINE = (12, 12, 20, 255)
CLEAR = (0, 0, 0, 0)

# ===== 1. Velocímetro (barras crescentes, verde -> amarelo -> laranja -> vermelho) =====
SPEEDO_W = 64
SPEEDO_H = 15
# 15 barras verticais de 3 px + 1 px de separação = 60 px (+2 px borda esq/dir = 64)
BAR_HEIGHTS = (4, 4, 5, 5, 6, 6, 7, 8, 8, 9, 10, 11, 11, 12, 13)
BAR_COLORS = (
    (32, 224, 64),
    (48, 232, 56),
    (80, 236, 48),
    (116, 240, 40),
    (156, 244, 32),
    (196, 244, 28),
    (232, 240, 24),
    (252, 228, 24),
    (252, 200, 24),
    (252, 168, 20),
    (252, 136, 20),
    (248, 100, 20),
    (244, 64, 24),
    (240, 36, 28),
    (252, 24, 44),
)


def _brighten(rgb: tuple[int, int, int], add: int) -> tuple[int, int, int, int]:
    return (min(255, rgb[0] + add), min(255, rgb[1] + add), min(255, rgb[2] + add), 255)


def _darken(rgb: tuple[int, int, int], mul: float) -> tuple[int, int, int, int]:
    return (int(rgb[0] * mul), int(rgb[1] * mul), int(rgb[2] * mul), 255)


def make_speedo_frame(level: int) -> Image.Image:
    """level 0..15 = quantas das 15 barras estão acesas."""
    im = Image.new("RGBA", (SPEEDO_W, SPEEDO_H), CLEAR)
    px = im.load()
    base_y = SPEEDO_H - 2  # y = 13 (linha 14 = contorno inferior)
    body = set()
    for i, bh in enumerate(BAR_HEIGHTS):
        x0 = 2 + i * 4
        y_top = base_y - bh + 1
        for x in range(x0, x0 + 3):
            for y in range(y_top, base_y + 1):
                body.add((x, y))
    # Contorno escuro 1 px em volta de cada barra (forma degrau suave)
    for x, y in body:
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                nx, ny = x + dx, y + dy
                if 0 <= nx < SPEEDO_W and 0 <= ny < SPEEDO_H and (nx, ny) not in body:
                    px[nx, ny] = OUTLINE
    # Preenchimento das barras (acesas ou apagadas)
    for i, bh in enumerate(BAR_HEIGHTS):
        x0 = 2 + i * 4
        y_top = base_y - bh + 1
        lit = i < level
        col = BAR_COLORS[i]
        for y in range(y_top, base_y + 1):
            for x in range(x0, x0 + 3):
                if lit:
                    if y == y_top:
                        px[x, y] = (255, 252, 210, 255) if (level == 15 and i >= 12) else _brighten(col, 48)
                    elif y == base_y:
                        px[x, y] = _darken(col, 0.72)
                    else:
                        px[x, y] = col + (255,)
                else:
                    px[x, y] = (34, 40, 54, 255) if y == y_top else (22, 26, 36, 255)
    return im


def gen_speedo() -> None:
    for sheet_idx in (0, 1):
        sheet = Image.new("RGBA", (SPEEDO_W, SPEEDO_H * 8), CLEAR)
        for k in range(8):
            sheet.paste(make_speedo_frame(sheet_idx * 8 + k), (0, k * SPEEDO_H))
        sheet.save(SPRITES / f"hud_speedo_{sheet_idx}.png")
        print(f"hud_speedo_{sheet_idx}.png", sheet.size)


# ===== 2. Dígitos grandes (12x12) para velocidade e colocação =====
# 8 colunas x 10 linhas por dígito, estilo arcade Top Gear 2
BIG_DIGITS = {
    0: (
        ".######.",
        "########",
        "##....##",
        "##...###",
        "##..####",
        "####..##",
        "###...##",
        "##....##",
        "########",
        ".######.",
    ),
    1: (
        "...###..",
        "..####..",
        ".#####..",
        "...###..",
        "...###..",
        "...###..",
        "...###..",
        "...###..",
        ".######.",
        ".######.",
    ),
    2: (
        ".######.",
        "########",
        "##....##",
        "......##",
        "..#####.",
        ".######.",
        "##......",
        "##......",
        "########",
        "########",
    ),
    3: (
        ".######.",
        "########",
        "##....##",
        "......##",
        "..#####.",
        "..#####.",
        "......##",
        "##....##",
        "########",
        ".######.",
    ),
    4: (
        "....###.",
        "...####.",
        "..#####.",
        ".###.##.",
        "###..##.",
        "########",
        "########",
        ".....##.",
        ".....##.",
        ".....##.",
    ),
    5: (
        "########",
        "########",
        "##......",
        "##......",
        "#######.",
        "########",
        "......##",
        "##....##",
        "########",
        ".######.",
    ),
    6: (
        ".######.",
        "########",
        "##......",
        "##......",
        "#######.",
        "########",
        "##....##",
        "##....##",
        "########",
        ".######.",
    ),
    7: (
        "########",
        "########",
        "##....##",
        ".....##.",
        "....##..",
        "...##...",
        "..###...",
        "..###...",
        "..###...",
        "..###...",
    ),
    8: (
        ".######.",
        "########",
        "##....##",
        "##....##",
        ".######.",
        ".######.",
        "##....##",
        "##....##",
        "########",
        ".######.",
    ),
    9: (
        ".######.",
        "########",
        "##....##",
        "##....##",
        "########",
        ".#######",
        "......##",
        "##....##",
        "########",
        ".######.",
    ),
}

BIG_GRAD = (
    (255, 255, 255),
    (252, 254, 255),
    (240, 248, 255),
    (228, 240, 252),
    (212, 228, 248),
    (196, 216, 244),
    (176, 200, 236),
    (160, 188, 228),
    (144, 174, 220),
    (132, 162, 212),
)


def gen_big_digits() -> None:
    for d, rows in BIG_DIGITS.items():
        im = Image.new("RGBA", (11, 12), CLEAR)
        px = im.load()
        on = {(x + 1, y + 1) for y, r in enumerate(rows) for x, ch in enumerate(r) if ch == "#"}
        # Contorno + leve sombra à direita/baixo (1 px extra em +1,+1)
        for x, y in on:
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < 11 and 0 <= ny < 12 and (nx, ny) not in on:
                        px[nx, ny] = OUTLINE
        for x, y in on:
            px[x, y] = BIG_GRAD[y - 1] + (255,)
        im.save(SPRITES / f"bigdig_{d}.png")
    print("bigdig_0..9.png (11x12 -> atlas 12x120)")


# ===== 3. Barra de marchas (AUTO + 1 2 3 4 5) =====
MINI_FONT = {
    "A": (".#.", "#.#", "###", "#.#", "#.#"),
    "U": ("#.#", "#.#", "#.#", "#.#", ".#."),
    "T": ("###", ".#.", ".#.", ".#.", ".#."),
    "O": (".#.", "#.#", "#.#", "#.#", ".#."),
    "E": ("###", "#..", "##.", "#..", "###"),
    "F": ("###", "#..", "##.", "#..", "#.."),
    "1": (".#.", "##.", ".#.", ".#.", "###"),
    "2": ("##.", "..#", ".#.", "#..", "###"),
    "3": ("##.", "..#", ".#.", "..#", "##."),
    "4": ("#.#", "#.#", "###", "..#", "..#"),
    "5": ("###", "#..", "##.", "..#", "##."),
}


def draw_mini(im: Image.Image, ch: str, x0: int, y0: int, fg, outline=OUTLINE) -> None:
    px = im.load()
    rows = MINI_FONT[ch]
    on = {(x0 + x, y0 + y) for y, r in enumerate(rows) for x, v in enumerate(r) if v == "#"}
    if outline:
        for x, y in on:
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < im.width and 0 <= ny < im.height and (nx, ny) not in on:
                        px[nx, ny] = outline
    for x, y in on:
        px[x, y] = fg


def gen_gears() -> None:
    w, h = 64, 10
    sheet = Image.new("RGBA", (w, h * 5), CLEAR)
    for gear in range(1, 6):
        im = Image.new("RGBA", (w, h), CLEAR)
        px = im.load()
        # Badge "AUTO" à esquerda (x=0..20, y=1..9)
        for y in range(1, 9):
            for x in range(0, 21):
                border = x in (0, 20) or y in (1, 8)
                px[x, y] = OUTLINE if border else (24, 34, 52, 255)
        for i, ch in enumerate("AUTO"):
            draw_mini(im, ch, 2 + i * 4 + (1 if i >= 2 else 0), 2, (168, 224, 255, 255), outline=None)
        # Marchas 1..5 (cada uma em bloco de 8 px a partir de x=23)
        for g in range(1, 6):
            gx = 23 + (g - 1) * 8
            active = (g == gear)
            if active:
                for y in range(0, 10):
                    for x in range(gx, gx + 8):
                        outer = x in (gx, gx + 7) or y in (0, 9)
                        rim = x in (gx + 1, gx + 6) or y in (1, 8)
                        if outer:
                            px[x, y] = OUTLINE
                        elif rim:
                            px[x, y] = (236, 72, 24, 255)
                        else:
                            px[x, y] = (36, 20, 20, 255)
                draw_mini(im, str(g), gx + 2, 2, (255, 244, 64, 255), outline=None)
            else:
                draw_mini(im, str(g), gx + 2, 2, (152, 164, 184, 255), outline=OUTLINE)
        sheet.paste(im, (0, (gear - 1) * h))
    sheet.save(SPRITES / "hud_gears.png")
    print("hud_gears.png", sheet.size)


# ===== 4. Barra de combustível horizontal (E ... F, 13 níveis 0..12) =====
FUEL_SEGS = 12
FUEL_COLS = (
    (244, 32, 32),
    (244, 48, 28),
    (248, 84, 24),
    (248, 128, 24),
    (252, 172, 24),
    (244, 212, 28),
    (204, 228, 32),
    (152, 232, 36),
    (96, 232, 44),
    (52, 232, 56),
    (32, 232, 68),
    (24, 236, 80),
)


def gen_fuel() -> None:
    w, h = 64, 9
    sheet = Image.new("RGBA", (w, h * (FUEL_SEGS + 1)), CLEAR)
    for lvl in range(FUEL_SEGS + 1):
        im = Image.new("RGBA", (w, h), CLEAR)
        px = im.load()
        # Letras E (esq) e F (dir) com contorno
        draw_mini(im, "E", 1, 2, (255, 96, 80, 255) if lvl <= 2 else (244, 244, 248, 255))
        draw_mini(im, "F", 59, 2, (80, 244, 112, 255) if lvl >= 9 else (244, 244, 248, 255))
        # Moldura horizontal da barra: x=7..56 (50 px: 1 px borda + 48 px miolo + 1 px borda), y=1..7
        for y in range(1, 8):
            for x in range(7, 57):
                if x in (7, 56) or y in (1, 7):
                    px[x, y] = OUTLINE
                else:
                    px[x, y] = (18, 22, 30, 255)
        # 12 segmentos (3 px largura + 1 px divisória = 48 px em x=8..55)
        for i in range(FUEL_SEGS):
            sx = 8 + i * 4
            lit = i < lvl
            col = FUEL_COLS[i]
            for y in range(2, 7):
                for x in range(sx, sx + 3):
                    if lit:
                        if y == 2:
                            px[x, y] = _brighten(col, 44)
                        elif y == 6:
                            px[x, y] = _darken(col, 0.72)
                        else:
                            px[x, y] = col + (255,)
                    else:
                        px[x, y] = (30, 34, 44, 255) if y == 2 else (20, 24, 32, 255)
        sheet.paste(im, (0, lvl * h))
    sheet.save(SPRITES / "hud_fuel.png")
    print("hud_fuel.png", sheet.size)


# ===== 5. Pontos do minimapa (4 cores de rivais + 2 fases do jogador) =====
def gen_dots() -> None:
    w, h = 8, 5
    # 0=red, 1=white, 2=purple, 3=blue, 4=player A (yellow), 5=player B (green)
    specs = (
        ("rival", (244, 48, 48, 255)),
        ("rival", (248, 248, 252, 255)),
        ("rival", (216, 72, 244, 255)),
        ("rival", (56, 184, 255, 255)),
        ("player", (255, 244, 32, 255)),
        ("player", (56, 255, 96, 255)),
    )
    sheet = Image.new("RGBA", (w, h * len(specs)), CLEAR)
    for idx, (kind, fg) in enumerate(specs):
        im = Image.new("RGBA", (w, h), CLEAR)
        px = im.load()
        if kind == "rival":
            # 4x4 centrado em (2, 2): contorno escuro + miolo 2x2 colorido
            for y in range(4):
                for x in range(4):
                    if (x in (0, 3)) and (y in (0, 3)):
                        continue
                    edge = x in (0, 3) or y in (0, 3)
                    px[x, y] = OUTLINE if edge else fg
        else:
            # 5x5 destaque do jogador: losango/quadrado brilhante com centro branco
            for y in range(5):
                for x in range(5):
                    if (x in (0, 4)) and (y in (0, 4)):
                        continue
                    edge = x in (0, 4) or y in (0, 4)
                    if edge:
                        px[x, y] = OUTLINE
                    elif x == 2 and y == 2:
                        px[x, y] = (255, 255, 255, 255)
                    else:
                        px[x, y] = fg
        sheet.paste(im, (0, idx * h))
    sheet.save(SPRITES / "hud_dots.png")
    print("hud_dots.png", sheet.size)


# ===== 6. Minimapas fechados (1 por pista, inspirados nas curvas de src/track.c) =====
MAP_W = 56
MAP_H = 30
MAP_MARGIN = 4
MAP_PTS = 16
TRACK_NAMES = ("usa", "bra", "jpn", "ita")


def parse_tracks() -> list[list[tuple[int, int, int]]]:
    txt = TRACK_C.read_text(encoding="utf-8")
    m = re.search(r"TRACK_SEGS\[NUM_TRACKS\]\[TRACK_NUM_SEGS\]\s*=\s*\{(.*?)\n\};", txt, re.S)
    assert m, "TRACK_SEGS não encontrado em src/track.c"
    blocks = re.findall(r"/\*\s*\d+:.*?\*/\s*\{(.*?)\n\s*\}", m.group(1), re.S)
    assert len(blocks) == 4, f"esperava 4 pistas, achei {len(blocks)}"
    tracks = []
    for blk in blocks:
        segs = [(int(a) * 16, int(b), int(c)) for a, b, c in re.findall(r"\{\s*(\d+),\s*(-?\d+),\s*(-?\d+)\s*\}", blk)]
        assert len(segs) == 20 and sum(s[0] for s in segs) == 9600
        tracks.append(segs)
    return tracks


def sample_curvature(segs: list[tuple[int, int, int]], u: float) -> float:
    u = u % 9600.0
    start = 0.0
    for idx, (length, curve, _) in enumerate(segs):
        if u < start + length or idx == len(segs) - 1:
            local = u - start
            if local < 128.0:
                prev_c = segs[idx - 1][1]
                return prev_c + (curve - prev_c) * (local / 128.0)
            return float(curve)
        start += length
    return 0.0


def build_closed_loop(segs: list[tuple[int, int, int]], k_mod: float, n_hi: int = 256):
    """Constrói um circuito fechado C^1 suave a partir das curvas reais da pista."""
    cs = [sample_curvature(segs, i * 9600.0 / n_hi) for i in range(n_hi)]
    mean_c = sum(cs) / n_hi
    # Integra direção: volta completa (2*pi) modulada pelas curvas da pista
    theta = 0.0
    thetas = []
    d_base = 2.0 * math.pi / n_hi
    for c in cs:
        thetas.append(theta)
        theta += d_base + k_mod * (c - mean_c) * (2.0 * math.pi / n_hi)
    # Remove derivada média para fechar suavemente sem quina no ponto 0
    vx = [math.cos(t) for t in thetas]
    vy = [math.sin(t) for t in thetas]
    mx = sum(vx) / n_hi
    my = sum(vy) / n_hi
    pts = []
    x = y = 0.0
    for dx, dy in zip(vx, vy):
        pts.append((x, y))
        x += dx - mx
        y += dy - my
    # Alinha o eixo principal na horizontal para aproveitar melhor 56x30
    cx = sum(p[0] for p in pts) / n_hi
    cy = sum(p[1] for p in pts) / n_hi
    pts = [(p[0] - cx, p[1] - cy) for p in pts]
    sxx = sum(p[0] * p[0] for p in pts)
    syy = sum(p[1] * p[1] for p in pts)
    sxy = sum(p[0] * p[1] for p in pts)
    ang = 0.5 * math.atan2(2.0 * sxy, sxx - syy)
    ca, sa = math.cos(-ang), math.sin(-ang)
    pts = [(p[0] * ca - p[1] * sa, p[0] * sa + p[1] * ca) for p in pts]
    # Ajusta escala para caber em (MAP_W - 2*M) x (MAP_H - 2*M) mantendo proporção
    xs = [p[0] for p in pts]
    ys = [p[1] for p in pts]
    rx = max(xs) - min(xs)
    ry = max(ys) - min(ys)
    avail_w = MAP_W - 2 * MAP_MARGIN - 1
    avail_h = MAP_H - 2 * MAP_MARGIN - 1
    # Leve ajuste de aspecto para ocupar bem o retângulo sem deformar demais
    sx = avail_w / max(rx, 1e-6)
    sy = avail_h / max(ry, 1e-6)
    scale = min(sx, sy)
    # Permite esticar no máximo 18% no eixo menor para melhor legibilidade
    scale_x = min(sx, scale * 1.18)
    scale_y = min(sy, scale * 1.18)
    ox = MAP_MARGIN + (avail_w - rx * scale_x) * 0.5 - min(xs) * scale_x
    oy = MAP_MARGIN + (avail_h - ry * scale_y) * 0.5 - min(ys) * scale_y
    return [(p[0] * scale_x + ox, p[1] * scale_y + oy) for p in pts]


def min_non_adjacent_dist(pts: list[tuple[float, float]]) -> float:
    n = len(pts)
    best = 1e9
    skip = n // 10
    for i in range(n):
        xi, yi = pts[i]
        for j in range(i + skip, n):
            if n - (j - i) < skip:
                continue
            d = math.hypot(xi - pts[j][0], yi - pts[j][1])
            if d < best:
                best = d
    return best


def pick_best_loop(segs: list[tuple[int, int, int]]):
    """Escolhe a maior modulação de curva que ainda evita sobreposição de traçado."""
    best = None
    for step in range(25, 1, -1):
        k = step * 0.05
        pts = build_closed_loop(segs, k)
        dmin = min_non_adjacent_dist(pts)
        if dmin >= 5.2:
            best = (pts, k, dmin)
            break
    if best is None:
        pts = build_closed_loop(segs, 0.15)
        best = (pts, 0.15, min_non_adjacent_dist(pts))
    return best


def render_minimap(pts: list[tuple[float, float]]) -> Image.Image:
    im = Image.new("RGBA", (MAP_W, MAP_H), CLEAR)
    px = im.load()
    # Distância mínima de cada pixel ao polígono fechado
    n = len(pts)
    segs = [(pts[i], pts[(i + 1) % n]) for i in range(n)]

    def dist_to_track(x: float, y: float) -> float:
        best = 1e9
        for (ax, ay), (bx, by) in segs:
            dx, dy = bx - ax, by - ay
            l2 = dx * dx + dy * dy
            t = 0.0 if l2 < 1e-9 else max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / l2))
            d = math.hypot(x - (ax + t * dx), y - (ay + t * dy))
            if d < best:
                best = d
        return best

    for y in range(MAP_H):
        for x in range(MAP_W):
            d = dist_to_track(x + 0.5, y + 0.5)
            if d <= 0.85:
                px[x, y] = (242, 246, 252, 255)
            elif d <= 1.35:
                px[x, y] = (176, 188, 206, 255)
            elif d <= 2.35:
                px[x, y] = (14, 16, 24, 255)

    # Marca da linha de largada/chegada no ponto 0 (traço vermelho dentro da pista, com borda escura)
    x0, y0 = pts[0]
    tx = pts[1][0] - pts[-1][0]
    ty = pts[1][1] - pts[-1][1]
    tl = math.hypot(tx, ty) or 1.0
    nx, ny = -ty / tl, tx / tl
    for s in (-1.0, 0.0, 1.0):
        sx = int(round(x0 + nx * s))
        sy = int(round(y0 + ny * s))
        if 0 <= sx < MAP_W and 0 <= sy < MAP_H:
            px[sx, sy] = (244, 48, 48, 255)
    for s in (-2.0, 2.0):
        sx = int(round(x0 + nx * s))
        sy = int(round(y0 + ny * s))
        if 0 <= sx < MAP_W and 0 <= sy < MAP_H:
            px[sx, sy] = OUTLINE
    return im


def gen_maps() -> None:
    tracks = parse_tracks()
    tables = []
    for name, segs in zip(TRACK_NAMES, tracks):
        hi_pts, k_used, dmin = pick_best_loop(segs)
        # Amostra MAP_PTS pontos igualmente espaçados em u (0..9600)
        n_hi = len(hi_pts)
        step = n_hi // MAP_PTS
        # Usa exatamente os MAP_PTS pontos também para o polígono (ou curva suave próxima):
        # checa o desvio máximo entre a corda linear e a curva de alta resolução.
        coarse = [(int(round(hi_pts[i * step][0])), int(round(hi_pts[i * step][1]))) for i in range(MAP_PTS)]
        # Desenha a partir da curva suave passando perto dos pontos; como MAP_PTS=16,
        # verifica erro máximo para garantir que os pontinhos fiquem sobre o traçado.
        max_dev = 0.0
        for i in range(MAP_PTS):
            p0 = coarse[i]
            p1 = coarse[(i + 1) % MAP_PTS]
            for f in range(step):
                t = f / step
                lx = p0[0] + (p1[0] - p0[0]) * t
                ly = p0[1] + (p1[1] - p0[1]) * t
                hx, hy = hi_pts[i * step + f]
                max_dev = max(max_dev, math.hypot(lx - hx, ly - hy))
        # Desenha o polígono suavizado com os pontos exatos se o desvio passar de 1.2 px
        draw_pts = hi_pts if max_dev <= 1.2 else [(float(x), float(y)) for x, y in coarse]
        im = render_minimap(draw_pts)
        im.save(SPRITES / f"map_{name}.png")
        tables.append((name, coarse))
        print(f"map_{name}.png {im.size} (k={k_used:.2f}, dmin={dmin:.1f}px, max_dev={max_dev:.2f}px)")

    # Emite src/track_maps.h
    lines = [
        "/* Gerado por scripts/gen_hud.py - nao editar. */",
        "#ifndef TOPGEAR_TRACK_MAPS_H",
        "#define TOPGEAR_TRACK_MAPS_H",
        "",
        f"#define MAP_PTS {MAP_PTS}",
        "",
        f"static const uint8_t TRACK_MAP_XY[NUM_TRACKS][MAP_PTS][2] = {{",
    ]
    for name, pts in tables:
        pairs = ", ".join(f"{{{x:2d},{y:2d}}}" for x, y in pts)
        lines.append(f"    /* {name.upper()} */ {{ {pairs} }},")
    lines += ["};", "", "#endif", ""]
    MAPS_H.write_text("\n".join(lines), encoding="utf-8")
    print(f"wrote {MAPS_H} ({4 * MAP_PTS * 2} bytes in ROM/RAM)")


def main() -> None:
    gen_speedo()
    gen_big_digits()
    gen_gears()
    gen_fuel()
    gen_dots()
    gen_maps()


if __name__ == "__main__":
    main()
