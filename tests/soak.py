"""TV와 라디오를 동시에 오래 재생하며 메모리와 끊김을 본다.

사용: python3 tests/soak.py <banana-air 실행 파일> <make_media.py 출력 폴더> [분, 기본 30]
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

BIN, MEDIA, MIN = sys.argv[1], sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 30
HERE = os.path.dirname(os.path.abspath(__file__))
WORK = tempfile.mkdtemp(prefix="banana-air-soak-")
PORT = os.environ.setdefault("BA_PORT", "8490")
server = subprocess.Popen([sys.executable, os.path.join(HERE, "stream_server.py"), MEDIA, os.path.join(WORK, "server")], stdout=subprocess.PIPE)
server.stdout.readline()
apps = {}
for kind, url in (("tv", "tv360/live.m3u8"), ("radio", "radio.mp3")):
    d = os.path.join(WORK, kind)
    os.makedirs(d)
    with open(os.path.join(d, kind + ".m3u"), "w", encoding="utf-8") as f:
        f.write(f"#EXTM3U\n#EXTINF:-1 tvg-id=\"{kind}\",{kind}\nhttp://localhost:{PORT}/c/{kind}/{url}\n")
    # 1분마다 목록을 오가고 커서를 움직인다. 재생에는 영향이 없어야 한다
    script = "A," + "wait:58800,Select,Down,Up,Select,R,L,Select,X,state," * int(MIN) + "state"
    log = open(os.path.join(d, "out.txt"), "wb")
    apps[kind] = subprocess.Popen([BIN, "--dir", d, "--size", "640x480", "--script", script], stdout=log, stderr=log,
                                  env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy"))
rss = {k: [] for k in apps}
t0 = time.time()
try:
    while any(p.poll() is None for p in apps.values()) and time.time() - t0 < MIN * 75:
        time.sleep(15)
        for k, p in apps.items():
            try:
                with open(f"/proc/{p.pid}/status") as f:
                    rss[k].append(int(re.search(r"VmRSS:\s+(\d+)", f.read())[1]) / 1024)
            except (OSError, TypeError):
                pass
finally:
    server.kill()
bad = 0
for k, p in apps.items():
    if p.poll() is None:
        p.kill()
    with open(os.path.join(WORK, k, "out.txt"), encoding="utf-8") as f:
        out = f.read()
    moves = re.findall(r"^\d+\.\d+ (\w+) ", out, re.M)
    states = re.findall(r"^state (\w+)", out, re.M)
    frames = re.findall(r"frames=(\d+)", out)
    r = rss[k][8:] or [0]         # 처음 2분은 자리를 잡는 시간
    q = max(1, len(r) // 4)
    a, b = sum(r[:q]) / q, sum(r[-q:]) / q
    ok = p.returncode == 0 and moves == ["connecting", "playing"] and set(states) == {"playing"} and b - a < 5
    bad += not ok
    print(f"{'통과' if ok else '실패'} {k}: {(time.time() - t0) / 60:.0f}분, 종료 코드 {p.returncode}, 상태 {moves}, 메모리 앞 {a:.1f}MB → 뒤 {b:.1f}MB (최대 {max(r):.1f}MB), 그림 {frames[-1] if frames else 0}장")
shutil.rmtree(WORK) if not bad else print("기록:", WORK)
sys.exit(bad)
