#!/usr/bin/env python3
"""Compila tests/test_logic.c com physics.c e track.c no PC e roda os testes."""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
with tempfile.TemporaryDirectory(prefix="tg-logic-") as tmp:
    exe = Path(tmp) / "test_logic"
    subprocess.run(["gcc", "-std=gnu99", "-O1", "-Wall", "-Wextra", "-fsanitize=address,undefined", "-fno-sanitize=shift-base",
                    "-I", str(ROOT / "src"), "-I", str(ROOT / "tests"),
                    str(ROOT / "tests/test_logic.c"), str(ROOT / "src/physics.c"),
                    str(ROOT / "src/track.c"), "-o", str(exe)], check=True)
    sys.exit(subprocess.run([str(exe)]).returncode)
