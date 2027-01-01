#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Exercise two native game loops over a deterministic in-memory radio."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ENGINE = ROOT.parents[1] / "submodule/raylib-lite-engine"
GAME = ROOT / "components/app_game"


def check(output=None):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        raise RuntimeError("Set PATH to a C compiler first")
    includes = ["include/raylib_lite", "compat/raylib/include", "host/include",
                "examples/common_components/examples_common/include"]
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / ("board_pair.exe" if os.name == "nt" else "board_pair")
        subprocess.run([
            compiler, "-std=c11", "-Wall", "-Wextra", "-Werror",
            "-DRAYLIB_LITE_HOST_SIMULATION=1", "-DSJ_PAIR_SIM=1",
            *(f"-I{ENGINE / path}" for path in includes), f"-I{GAME / 'include'}",
            str(Path(__file__).with_suffix(".c")),
            str(ROOT / "components/app_game_runtime/view.c"),
            *map(str, sorted(GAME.glob("*.c"))), "-lm", "-o", str(exe),
        ], check=True, timeout=120)
        subprocess.run([str(exe)] + (["--frames"] if output else []),
                       cwd=tmp, check=True, timeout=30)
        if output:
            from PIL import Image
            output.mkdir(parents=True, exist_ok=True)
            for frame in Path(tmp).glob("*.rgb"):
                image = Image.frombytes("RGB", (480, 480), frame.read_bytes())
                image.save(output / (frame.stem + ".png"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, help="save both screens at each checkpoint")
    check(parser.parse_args().output)
