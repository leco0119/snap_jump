#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Build a self-contained local co-op player with the pinned Zig and Engine."""

import argparse
import base64
import json
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
ENGINE = ROOT.parents[1] / "submodule/raylib-lite-engine"
ENGINE_SOURCES = (
    "host/host_module_bridge.c", "host/host_video_backend.c", "host/host_clock.c",
    "host/host_asset_runtime.c", "src/runtime/raylib_lite_raylib_port.c",
    "src/renderer/raylib_lite_renderer.c", "src/renderer/raylib_lite_renderer_raylib.c",
    "src/renderer/raylib_lite_rgb565.c", "src/renderer/raylib_lite_raylib_impl.c",
    "src/fx/raylib_lite_fx.c", "src/renderer/raylib_lite_tilemap.c",
)
ENGINE_INCLUDES = (
    "host/include", "host", "examples/common_components/examples_common/include",
    "include/raylib_lite", "compat/raylib/include",
)


def compile_game(zig, output):
    manifest = json.loads((ROOT / "game.sim.json").read_text(encoding="utf-8"))
    subprocess.run([
        zig, "cc", "-target", "wasm32-wasi", "-mexec-model=reactor",
        "-O3", "-std=c11", "-DRAYLIB_LITE_HOST_SIMULATION=1", "-Wl,--strip-all",
        *(f"-I{ENGINE / name}" for name in ENGINE_INCLUDES),
        f"-I{ROOT / 'main'}", str(HERE / "browser.c"),
        *(str(ROOT / name) for name in manifest["sources"]),
        *(str(ENGINE / name) for name in ENGINE_SOURCES),
        "-lm", "-o", str(output),
    ], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--zig", default="zig")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        binary = Path(directory) / "snap_jump.wasm"
        compile_game(args.zig, binary)
        payload = base64.b64encode(binary.read_bytes()).decode("ascii")
    page = (ROOT / "tools/sim/play.html").read_text(encoding="utf-8")
    player = (HERE / "browser.js").read_text(encoding="utf-8")
    marker = "<!-- SNAP_JUMP_PLAYER -->"
    if page.count(marker) != 1 or player.count("WASM_BASE64") != 1:
        raise RuntimeError("Expected one offline player and one binary.")
    page = page.replace(marker, "<script>" + player.replace("WASM_BASE64", payload) + "</script>")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(page, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
