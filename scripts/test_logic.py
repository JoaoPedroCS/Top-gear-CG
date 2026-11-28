#!/usr/bin/env python3
"""Testes no PC: lógica do jogo (physics.c + track.c) e áudio da versão Linux."""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FLAGS = ["-std=gnu99", "-O1", "-Wall", "-Wextra", "-fsanitize=address,undefined",
         "-fno-sanitize=shift-base", "-I", str(ROOT / "src"), "-I", str(ROOT / "tests")]
SUITES = {
    "test_logic": (["tests/test_logic.c", "src/physics.c", "src/track.c"], []),
    "test_native_audio": (["tests/test_native_audio.c", "native/audio_native.c"],
                          ["-lpthread", "-ldl"]),
}

failed = 0
with tempfile.TemporaryDirectory(prefix="tg-logic-") as tmp:
    for name, (sources, libs) in SUITES.items():
        exe = Path(tmp) / name
        subprocess.run(["gcc", *FLAGS, *[str(ROOT / s) for s in sources], "-o", str(exe), *libs],
                       check=True)
        failed |= subprocess.run([str(exe)]).returncode
sys.exit(1 if failed else 0)
