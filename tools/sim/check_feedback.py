#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Run the native effect path with a memory sink on the Host."""

import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ENGINE = ROOT.parents[1] / "submodule/raylib-lite-engine"
AUDIO = ENGINE / "examples/common_components/examples_audio"


def check():
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        raise RuntimeError("Set PATH to a C compiler first")
    includes = ["tests/fakes/esp_mosaico_port/audio", "include/raylib_lite", "compat/raylib/include", "src/assets"]
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / ("feedback.exe" if os.name == "nt" else "feedback")
        subprocess.run([
            compiler, "-std=c11", "-Wall", "-Wextra", "-Werror",
            *(f"-I{ENGINE / path}" for path in includes), f"-I{AUDIO}",
            str(Path(__file__).with_suffix(".c")), str(AUDIO / "game_audio.c"),
            str(ENGINE / "src/assets/raylib_lite_assets.c"),
            str(ENGINE / "src/audio/raylib_lite_audio_decode.c"),
            str(ENGINE / "src/audio/raylib_lite_audio_mixer.c"),
            "-lm", "-o", str(exe),
        ], check=True, timeout=120)
        subprocess.run([str(exe)], check=True, timeout=10)


if __name__ == "__main__":
    check()
