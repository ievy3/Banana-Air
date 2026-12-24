#!/usr/bin/env python3
"""세 픽셀 테마의 라디오 그림을 코드로 그린다: python3 tools/radio_art.py [night] [dial] [wave]

tools/radio/<테마>.py -> assets/radio/<테마>.png. 320x160칸이고 640x480 화면에서 한 칸이 2픽셀이라 글자의 픽셀과 굵기가 같다.
이름을 적지 않으면 셋을 모두 그린다. 파이썬 기본 라이브러리만 쓴다.
"""
import os
import runpy
import sys

HERE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "radio")
THEMES = ("night", "dial", "wave")

sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
for theme in sys.argv[1:] or THEMES:
    if theme not in THEMES:
        raise SystemExit(f"모르는 테마: {theme}")
    runpy.run_path(os.path.join(HERE, theme + ".py"), run_name="__main__")
    print(theme)
