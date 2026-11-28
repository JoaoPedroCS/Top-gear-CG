#!/usr/bin/env python3
"""Junta vários sprites pequenos em atlas (o Studio aceita no máximo 128 assets).

Os PNGs individuais continuam sendo as fontes editáveis. Para cada atlas descrito
em assets/atlas.json este script gera:

  * assets/sprites/atlas_<nome>.png  (é o que vai para a SDRAM / manifest.json)
  * src/atlas.h                      com as MESMAS macros de antes para cada
    membro (X_ADDR, X_PALETTE_ADDR, X_WIDTH, X_HEIGHT) + X_VIS_WIDTH.

Como funciona: os membros são empilhados verticalmente. A largura do atlas é
múltipla de 4, então cada membro começa alinhado a uma palavra da SDRAM:
endereço = ATLAS_ADDR + y * (largura / 4). X_WIDTH é a largura do atlas (usada
para copiar e desenhar); o restante da linha é transparente.

  align = "left":   o desenho fica encostado à esquerda (sprites posicionados pelo canto)
  align = "center": margem tal que `cx - (X_WIDTH >> 1)` cai no mesmo pixel que
                    `cx - (X_VIS_WIDTH >> 1)` (sprites centralizados)

O build.py chama este script automaticamente.
"""
from __future__ import annotations

import io
import json
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
ASSETS = ROOT / "assets"
SPRITES = ASSETS / "sprites"
MAX_SIDE = 127


def macro(name: str) -> str:
    return name.rsplit(".", 1)[0].upper()


def save_if_changed(path: Path, data: bytes) -> None:
    if not path.is_file() or path.read_bytes() != data:
        path.write_bytes(data)


def main() -> None:
    spec = json.loads((ASSETS / "atlas.json").read_text(encoding="utf-8"))
    lines = [
        "/* Gerado por scripts/gen_atlas.py - nao editar. */",
        "#ifndef TOPGEAR_ATLAS_H",
        "#define TOPGEAR_ATLAS_H",
        "",
        '#include "generated_assets.h"',
        "",
    ]
    for atlas in spec["atlases"]:
        name, align = atlas["name"], atlas["align"]
        ims = [Image.open(SPRITES / m).convert("RGBA") for m in atlas["members"]]
        width = (max(i.width for i in ims) + 3) & ~3
        height = sum(i.height for i in ims)
        if width > MAX_SIDE or height > MAX_SIDE:
            raise ValueError(f"atlas {name}: {width}x{height} passa de {MAX_SIDE}x{MAX_SIDE}")
        out = Image.new("RGBA", (width, height), (0, 0, 0, 0))
        y = 0
        key = macro(f"atlas_{name}.png")
        for member, im in zip(atlas["members"], ims):
            x = (width >> 1) - (im.width >> 1) if align == "center" else 0
            out.paste(im, (x, y))
            m = macro(member)
            lines += [
                f"#define {m}_ADDR ({key}_ADDR + {y * width // 4}u)",
                f"#define {m}_PALETTE_ADDR {key}_PALETTE_ADDR",
                f"#define {m}_WIDTH {width}u",
                f"#define {m}_HEIGHT {im.height}u",
                f"#define {m}_VIS_WIDTH {im.width}u",
                "",
            ]
            y += im.height
        colors = {p[:3] for p in out.getdata() if p[3] >= 128}
        if len(colors) > 255:
            raise ValueError(f"atlas {name}: {len(colors)} cores (máximo 255 sem perda)")
        buf = io.BytesIO()
        out.save(buf, "PNG")
        save_if_changed(SPRITES / f"atlas_{name}.png", buf.getvalue())
    lines += ["#endif", ""]
    save_if_changed(ROOT / "src" / "atlas.h", "\n".join(lines).encode())


if __name__ == "__main__":
    main()
