"""Exercise the shared GLES textures with Mesa software rendering on Linux.

Usage: python3 tests/visualizer_test.py path/to/banana-air
"""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile


def run(binary, folder, script):
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", SDL_RENDER_DRIVER="opengles2",
               SDL_AUDIODRIVER="dummy", EGL_PLATFORM="surfaceless", LIBGL_ALWAYS_SOFTWARE="1")
    with tempfile.TemporaryDirectory(dir=folder) as home:
        for name in ("tv.m3u", "radio.m3u"):
            shutil.copy(Path(__file__).parent / "lists" / name, home)
        settings = {"visuals": True, "waves": True, "visualFull": True, "volume": 0}
        Path(home, "state.json").write_text(json.dumps({"version": 1, "settings": settings}))
        result = subprocess.run([binary, "--mock", "--dir", home, "--size", "1024x768",
                                 "--script", script], env=env, timeout=60, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        print(result.stdout, end="")
        result.check_returncode()
        assert result.stdout.count("opengles2, unit 3") == 2, "Two GLES panels required"
        return result.stdout


def main(binary):
    tv = "A,wait:1500,state,Up,wait:300,state,Up,wait:300,state"
    radio = "A,wait:2200,state,Up,wait:800,Down,wait:700,Down,wait:900,state"
    with tempfile.TemporaryDirectory(prefix="banana-air-visual-") as folder:
        out = run(binary, folder, tv)
        assert "visualizer:" not in out, "TV alone allocated a visualizer"
        assert re.findall(r"state playing ch=tv:.*?fill=(\d) vfull=1", out) == ["0", "1", "0"]
        out = run(binary, folder, f"R,{radio},Select,L,{tv},Select,R,{radio}")
        events = re.findall(r"visualizer: (\d+ presets|released)|state playing ch=(radio|tv):", out)
        order = [action or channel for action, channel in events]
        assert order == ["24 presets", "radio", "radio", "released", "tv", "tv", "tv",
                         "24 presets", "radio", "radio", "released"], order
        assert re.findall(r"visualizer: (.*)", out) == ["24 presets", "released"] * 2
        assert len(re.findall(r"state playing ch=radio:.*?vfull=1", out)) == 4
        draws = [int(n) for n in re.findall(r"state playing ch=radio:.*?top=(\d+)", out)]
        assert draws[1] - draws[0] > 4 and draws[3] - draws[2] > 4, draws
    print("TV-only startup and radio/TV/radio GLES transitions passed")


if __name__ == "__main__":
    main(sys.argv[1])
