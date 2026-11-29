#!/usr/bin/env python3
"""Build a standalone native Linux (X11 + PulseAudio) executable of Top Gear
using the exact unmodified game sources in src/, without touching the Riscplay deliverable.
"""
from __future__ import annotations

import json
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC_DIR = ROOT / "src"
NATIVE_DIR = ROOT / "native"
DIST_DIR = ROOT / "dist"


def generate_assets_c(prog_path: Path, out_c: Path) -> None:
    """Extract the exact SDRAM blocks from dist/topgear.json.prog into a C array."""
    pkg = json.loads(prog_path.read_text(encoding="utf-8"))
    blocks = [b for b in pkg if int(b["type"]) == 1]
    if not blocks:
        raise RuntimeError("Nenhum bloco de sprites encontrado em " + str(prog_path))

    min_addr = min(int(b["addr"], 16) for b in blocks)
    max_end = 0
    parsed = []
    for b in blocks:
        addr = int(b["addr"], 16)
        vals = json.loads(b["value"]) if isinstance(b["value"], str) else b["value"]
        parsed.append((addr, vals))
        max_end = max(max_end, addr + len(vals))

    length = max_end - min_addr
    buf = [0] * length
    for addr, vals in parsed:
        off = addr - min_addr
        buf[off : off + len(vals)] = vals

    lines = [
        "#include <stdint.h>",
        f"const uint32_t NATIVE_SDRAM_BASE = 0x{min_addr:X}u;",
        f"const uint32_t NATIVE_SDRAM_LEN  = {length}u;",
        "const uint32_t NATIVE_SDRAM_DATA[] = {",
    ]
    for i in range(0, length, 8):
        chunk = ",".join(f"0x{v:08X}u" for v in buf[i : i + 8])
        lines.append("    " + chunk + ",")
    lines.append("};")
    out_c.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> None:
    prog_path = DIST_DIR / "topgear.json.prog"
    if not prog_path.is_file():
        raise RuntimeError("Rode primeiro: python3 scripts/build.py")

    out_bin = DIST_DIR / "topgear-linux"
    game_c = ("main.c", "track.c", "physics.c", "render.c")
    game_h = ("game.h", "track.h", "track_maps.h", "music.h", "generated_assets.h", "atlas.h", "riscplay_audio.h")

    with tempfile.TemporaryDirectory(prefix="topgear-native-") as tmp:
        tmp_dir = Path(tmp)
        for name in (*game_c, *game_h):
            (tmp_dir / name).write_bytes((SRC_DIR / name).read_bytes())
        for name in ("console.h", "platform_x11.c", "audio_native.c"):
            (tmp_dir / name).write_bytes((NATIVE_DIR / name).read_bytes())

        assets_c = tmp_dir / "sdram_assets.c"
        generate_assets_c(prog_path, assets_c)

        cmd = [
            "gcc",
            "-O2",
            "-std=gnu99",
            "-Wall",
            "-Wextra",
            f"-I{tmp_dir}",
            *[str(tmp_dir / f) for f in game_c],
            str(tmp_dir / "platform_x11.c"),
            str(tmp_dir / "audio_native.c"),
            str(assets_c),
            "-lX11",
            "-lpthread",
            "-ldl",
            "-o",
            str(out_bin),
        ]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.stdout:
            print(res.stdout, end="")
        if res.stderr:
            print(res.stderr, end="")
        if res.returncode != 0:
            sys.exit(res.returncode)

    print(f"[native] Built {out_bin} ({out_bin.stat().st_size:,} bytes)")


if __name__ == "__main__":
    main()
