"""로컬 방송 서버로 실제 재생기를 점검한다. 바깥 인터넷은 쓰지 않는다.

사용: python3 tests/stream_test.py <banana-air 실행 파일> <make_media.py 출력 폴더> [이름 일부 ...]
여러 시험을 함께 돌려서 1분 남짓이면 끝난다.
"""
import concurrent.futures
import json
import math
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import threading
import time

BIN, MEDIA, ONLY = sys.argv[1], sys.argv[2], sys.argv[3:]
RUNNER = os.environ.get("BA_RUNNER", "").split()        # 예: qemu-aarch64-static -L /usr/aarch64-linux-gnu
SLOW = float(os.environ.get("BA_SLOW", "1"))            # 느린 실행 환경에서 기다리는 시간을 늘린다
HERE = os.path.dirname(os.path.abspath(__file__))
WORK = tempfile.mkdtemp(prefix="banana-air-stream-")
H, S = "http://localhost:8390/c/{}/", "https://localhost:{}/c/{}/"
TESTS = []


class Run:
    """앱을 한 번 실행한 결과"""
    def __init__(self, name, tv=(), radio=(), script="", audio="dummy", env=(), kill=0, args=(), menu=0, etc=None, files=None):
        self.name = name
        self.dir = os.path.join(WORK, name)
        os.makedirs(self.dir)
        for f, items in (("tv.m3u", tv), ("radio.m3u", radio)):
            if items:
                with open(os.path.join(self.dir, f), "w", encoding="utf-8") as o:
                    o.write("#EXTM3U\n" + "".join(f'#EXTINF:-1 tvg-id="{i}",{i}\n{u}\n' for i, u in items))
        for f, text in (files or {}).items():
            with open(os.path.join(self.dir, f), "w", encoding="utf-8") as o:
                o.write(text)
        # 방송 소리만 재는 시험이 많아 메뉴 소리는 따로 정할 때만 켠다
        with open(os.path.join(self.dir, "state.json"), "w", encoding="utf-8") as o:
            json.dump({"version": 1, "tab": "tv" if tv or not radio else "radio", "settings": {"menuSounds": menu}}, o)
        e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER=audio, SDL_DISKAUDIOFILE=os.path.join(self.dir, "sound.raw"),
                 BANANA_AIR_CA=os.path.join(WORK, "server", "ca.pem"), **dict(env))
        script = re.sub(r"wait:(\d+)", lambda m: f"wait:{int(int(m[1]) * SLOW)}", script)
        # etc가 있으면 이 앱에게만 그 폴더가 /etc로 보인다
        box = ["unshare", "-rm", "sh", "-c", 'mount --bind "$0" /etc && exec "$@"', etc] if etc else []
        p = subprocess.Popen([*box, *RUNNER, BIN, "--dir", self.dir, "--size", "640x480", "--shots", self.dir, *args, "--script", script],
                             env=e, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        self.heard, lines = [], []

        def read():
            for l in p.stdout:
                # state 줄마다 그때까지 나온 소리의 길이(초)도 적는다. audio="disk"일 때만 쓸 수 있다
                if l.startswith(b"state ") and audio == "disk":
                    f = e["SDL_DISKAUDIOFILE"]
                    self.heard.append(os.path.getsize(f) / 4 / 48000 if os.path.exists(f) else 0)
                lines.append(l)
        reader = threading.Thread(target=read, daemon=True)
        reader.start()
        t = time.time()
        if kill:
            time.sleep(kill)
            t = time.time()
            p.send_signal(signal.SIGTERM)
        try:
            p.wait(timeout=100)
        except subprocess.TimeoutExpired:
            p.kill()
            p.wait()
            lines.append("\n시간 초과".encode())
        self.took = time.time() - t
        reader.join(10)
        self.code = p.returncode
        self.out = b"".join(lines).decode("utf-8", "replace")
        if re.search(r"Sanitizer|runtime error:", self.out):    # 메모리 검사를 켠 빌드로 돌릴 때
            raise AssertionError("메모리 검사 오류\n" + self.out[-4000:])
        self.moves = [(float(m[1]), m[2], m[3], m[4] or "") for m in re.finditer(r"^(\d+\.\d+) (\w+) (\S+)(?: err=([\w-]+))?$", self.out, re.M)]
        self.states = [dict(re.findall(r'(\w+)=("[^"]*"|\S+)', l), st=l.split()[1]) for l in self.out.splitlines() if l.startswith("state ")]

    def seq(self):
        return [m[1] + (":" + m[3] if m[3] else "") for m in self.moves]

    def requests(self, part=""):
        path = os.path.join(WORK, "server", "requests.log")
        if not os.path.exists(path):    # 아직 아무 요청도 받지 않음
            return []
        with open(path, encoding="utf-8") as f:
            return [l.split(" ", 1)[0:2] for l in f.read().splitlines() if f"/c/{self.name}/" in l and part in l]


def test(f):
    TESTS.append(f)
    return f


def need(ok, why, r):
    if not ok:
        raise AssertionError(f"{why}\n{r.out[-1500:]}")


def tones(path, names=(440, 550, 660, 880, 1320), win=4800, least=120):
    """0.1초마다 들리는 소리 높이 목록"""
    with open(path, "rb") as f:
        raw = f.read()
    n = len(raw) // 4
    left = struct.unpack("<" + "hh" * n, raw[:n * 4])[0::2]
    out = []
    for i in range(0, n - win, win):
        w = left[i:i + win]
        got = []
        for hz in names:
            k, a, b = 2 * math.cos(2 * math.pi * hz / 48000), 0.0, 0.0
            for x in w:
                a, b = x + k * a - b, a
            if math.sqrt(max(0, a * a + b * b - k * a * b)) * 2 / win > least:
                got.append(hz)
        out.append(got)
    return out


# ---- 정상 재생 ----
def per_sound(r):
    """첫 state와 둘째 state 사이에서 소리 1초에 나온 그림 수. PC 시계로 나누지 않는 까닭은 tv_loop에 있다"""
    sound = r.heard[1] - r.heard[0]
    need(sound > 1, f"소리가 거의 나오지 않음 {sound:.1f}", r)
    fps = (int(r.states[1]["frames"]) - int(r.states[0]["frames"])) / sound
    need(fps > 25, f"소리 1초에 그림이 적음 {fps:.1f}", r)
    return fps


@test
def tv_hls(n):
    r = Run(n, tv=[("t", H.format(n) + "tv360/live.m3u8")], script="A,wait:4000,state,wait:3000,state,shot:tv,A,wait:300,state,wait:3500,state,A,wait:3000,state", audio="disk")
    need([s["st"] for s in r.states] == ["playing", "playing", "stopped", "stopped", "playing"], "재생-정지-다시 보기", r)
    fps = per_sound(r)
    # 정지한 뒤에는 요청이 없어야 한다
    q = [float(x[0]) for x in r.requests("GET")]
    gap = max(b - a for a, b in zip(q, q[1:]))
    need(gap > 3.2, f"정지 중에도 요청이 있음 {gap:.1f}", r)
    return f"첫 화면 {r.moves[1][0] - r.moves[0][0]:.1f}초, 소리 1초에 그림 {fps:.1f}장"


@test
def tv_loop(n):
    # 30초짜리가 처음으로 돌아가며 시각이 튀는 구간(DISCONTINUITY)을 반드시 지난다
    r = Run(n, tv=[("t", H.format(n) + "tv480/live.m3u8")], script="A," + "wait:4000,state," * 9, audio="disk")
    need(r.seq() == ["connecting", "playing"], "중간에 끊기지 않음", r)
    # 그림은 소리에 맞춰 나오고, 시험용 소리는 바쁜 PC에서 실제 시간보다 느리게 나온다. 그래서 PC 시계가 아니라 나온 소리의 길이로 나눈다.
    # 받거나 푸는 일이 늦어 소리가 비면 무음도 길이에 들어가므로, 앱이 느린 것은 그대로 드러난다. 방송은 초당 30장이다
    f = [int(s["frames"]) for s in r.states]
    sound = [b - a for a, b in zip(r.heard[1:], r.heard[2:])]
    need(len(sound) == 7 and min(sound) > 1, f"소리가 거의 나오지 않음 {sound}", r)
    fps = [(b - a) / s for a, b, s in zip(f[1:], f[2:], sound)]
    need(min(fps) > 25, "소리 1초에 그림이 적음 " + " ".join(f"{x:.1f}" for x in fps), r)
    return f"소리 1초에 그림 {min(fps):.1f}~{max(fps):.1f}장, 소리 속도 {100 * sum(sound) / 28.7 / SLOW:.0f}%"


@test
def tv_variant(n):
    r = Run(n, tv=[("t", H.format(n) + "master.m3u8")], script="A,wait:4000,state")
    need(r.states[-1]["st"] == "playing", "재생", r)
    need(r.requests("tv720/") and not r.requests("tv1080/") and not r.requests("tv360/"), "720p만 받음", r)


@test
def tv_gzip(n):
    """묻지 않아도 재생목록을 gzip으로 보내는 서버. 다시 받을 때마다 압축했다 안 했다 한다"""
    r = Run(n, tv=[("t", H.format(n) + "gz/tv360/live.m3u8")], script="A,wait:9000,state,A,wait:300,A,wait:3000,state")
    need([s["st"] for s in r.states] == ["playing"] * 2 and r.seq() == ["connecting", "playing", "stopped", "connecting", "playing"], "압축된 재생목록을 재생", r)
    got = len(r.requests("live.m3u8"))
    need(got >= 6, f"목록을 여러 번 받음 {got}", r)
    return f"재생목록 {got}번"


@test
def tv_fmp4(n):
    """fMP4 조각으로 된 HLS. 두 번째 채널은 영상의 머리(init.mp4)와 조각까지 모두 gzip으로 온다"""
    r = Run(n, tv=[("a", H.format(n) + "fmp4/index.m3u8"), ("b", H.format(n) + "gz/fmp4/index.m3u8")], script="A,wait:4000,state,R,wait:4000,state")
    need([s["st"] for s in r.states] == ["playing"] * 2 and r.seq() == ["connecting", "playing"] * 2, "그대로 온 것과 압축된 것을 재생", r)
    need(r.requests("gz/fmp4/init.mp4"), "압축된 머리를 받음", r)


@test
def tv_aes(n):
    r = Run(n, tv=[("t", H.format(n) + "aes.m3u8")], script="A,wait:4000,state")
    need(r.states[-1]["st"] == "playing", "AES-128 HLS", r)


@test
def tv_hevc(n):
    r = Run(n, tv=[("t", H.format(n) + "hevc/live.m3u8")], script="A,wait:4000,state")
    need(r.states[-1]["st"] == "playing", "HEVC HLS", r)


@test
def tv_ts(n):
    r = Run(n, tv=[("t", H.format(n) + "tv.ts")], script="A,wait:4000,state,wait:3000,state", audio="disk")
    need([s["st"] for s in r.states] == ["playing"] * 2, "MPEG-TS 직접 연결", r)
    return f"소리 1초에 그림 {per_sound(r):.1f}장"


@test
def radio_mp3(n):
    r = Run(n, radio=[("r", H.format(n) + "radio.mp3")], script="A,wait:2000,state,wait:6000,state,A,wait:1000,state", audio="disk")
    need([s["st"] for s in r.states] == ["playing", "playing", "stopped"], "재생과 정지", r)
    need("바나나 재즈 - 밤 산책" in r.out and "It's 바나나 - 새벽" in r.out, "곡 정보와 바뀐 곡 정보", r)
    need(r.requests("GONE"), "정지하면 연결을 닫음", r)
    t = tones(os.path.join(r.dir, "sound.raw"))
    mid = [x for x in t if x]
    need(len(mid) > 50 and all(x == [880] for x in mid), "방송과 같은 소리", r)
    gaps = "".join("1" if x else "0" for x in t).strip("0")
    need("0" not in gaps, "중간에 소리가 끊기지 않음", r)
    return f"첫 소리 {r.moves[1][0] - r.moves[0][0]:.1f}초, 끊김 없음"


@test
def radio_aac(n):
    r = Run(n, radio=[("r", H.format(n) + "radio.aac")], script="A,wait:4000,state")
    need(r.states[-1]["st"] == "playing" and r.states[-1]["title"] == '""', "AAC 라디오, 없는 곡 정보는 비움", r)


@test
def radio_hls(n):
    r = Run(n, radio=[("r", H.format(n) + "aac/live.m3u8")], script="A,wait:4000,state")
    need(r.states[-1]["st"] == "playing", "소리만 있는 HLS", r)


@test
def radio_pls(n):
    r = Run(n, radio=[("r", H.format(n) + "radio.pls")], script="A,wait:3000,state")
    need(r.states[-1]["st"] == "playing", "PLS 재생목록", r)


@test
def av_sync(n):
    r = Run(n, tv=[("t", H.format(n) + "sync/live.m3u8")], script="A,wait:11000", args=("--sync",))
    fl, be = ([int(x) for x in re.findall(k + r" (\d+)", r.out)] for k in ("flash", "beep"))
    d = [min((b - f for b in be), key=abs) for f in fl[1:]]
    need(len(d) >= 3, "번쩍임과 소리를 셈", r)
    # 소리는 장치에 넘긴 시각이라 귀에 들리는 것은 21ms쯤 뒤다
    mid = sorted(d)[len(d) // 2] + 21
    need(abs(mid) < 80 * SLOW, f"소리가 그림보다 {mid}ms 늦음 {d}", r)
    return f"소리와 그림 차이 {mid}ms"


# ---- 메뉴 소리 ----
# 탭을 바꿀 때는 988Hz와 1319Hz 두 음이 이어서 난다
@test
def menu_sound(n):
    # 방송이 없을 때: 탭을 세 번 바꾸면 세 번 들리고, 음량을 바꾸면 크기가 따라 바뀐다
    got = {}
    for v in (0, 20, 60, 100):
        r = Run(f"{n}-{v}", radio=[("r", "http://localhost:1/none")], script="R,wait:900,R,wait:900,R,wait:900,state", audio="disk", args=("--mock",), menu=v)
        path = os.path.join(r.dir, "sound.raw")
        if not v:
            need(not os.path.exists(path), "끄면 소리 장치도 열지 않음", r)
            continue
        with open(path, "rb") as f:
            raw = f.read()
        s = [abs(x) for x in struct.unpack("<%dh" % (len(raw) // 2), raw)[0::2]]
        loud = [max(s[i:i + 2400]) > 100 for i in range(0, len(s), 2400)]
        bursts = sum(b and not a for a, b in zip([False] + loud, loud))
        need(bursts == 3, f"세 번 들림 {bursts}", r)
        got[v] = max(s) / 32768
    need(0.18 < got[60] < 0.26 and got[100] < 0.7, f"기본 크기 {got}", r)
    need(abs(got[20] / got[100] - 0.04) < 0.005 and abs(got[60] / got[100] - 0.36) < 0.01, f"음량에 따른 크기 {got}", r)
    return " ".join(f"{k}%={v:.3f}" for k, v in got.items())


@test
def menu_quiet_on_air(n):
    # 탭 소리는 방송을 켜기 전과 멈춘 뒤에만 나고, 라디오가 나오는 동안에는 탭을 바꿔도 방송만 들린다
    r = Run(n, radio=[("r", H.format(n) + "radio.mp3")], script="R,wait:500,L,wait:500,A,wait:3000,Select,wait:500," + "R,wait:500," * 4 + "state,Select,A,wait:1500,state,Select,wait:500,R,wait:800", audio="disk", menu=60)
    need([s["st"] for s in r.states] == ["playing", "stopped"], "재생과 정지", r)
    path = os.path.join(r.dir, "sound.raw")
    # 방송은 크기 990인 음이다. 짧은 메뉴 소리가 이 음의 자리에 조금 새어 들어도 방송으로 세지 않게 크기로 가른다
    on = [i for i, x in enumerate(tones(path, names=(880,), least=600)) if x]
    need(len(on) > 30 and on[-1] - on[0] + 1 == len(on), f"방송이 끊기지 않음 {on}", r)
    # 다른 버튼의 소리는 1319Hz 자리에 200도 되지 않는다
    menu = [bool(x) for x in tones(path, names=(1319,), least=300)]
    at = [i for i, (a, b) in enumerate(zip([False] + menu, menu)) if b and not a]
    need([i < on[0] for i in at] == [True, True, False] and at[2] > on[-1], f"방송 전에 두 번, 뒤에 한 번 {at} 방송 {on[0]}~{on[-1]}", r)
    return f"방송 {len(on) / 10:.1f}초 동안 메뉴 소리 없음, 앞뒤로 3번"


@test
def menu_after_long_radio(n):
    # 20초 넘게 듣다가 멈추고 바로 메뉴를 움직여도 소리가 늦지 않게, 장치를 닫았다 다시 열지 않는다. 다시 열면 녹음 파일이 처음부터 새로 써진다
    r = Run(n, radio=[("r", H.format(n) + "radio.mp3")], script="A,wait:22000,state,A,Select,R,wait:1500,state", audio="disk", menu=60)
    need([s["st"] for s in r.states] == ["playing", "stopped"], "재생과 정지", r)
    need(r.heard[0] > 10 and r.heard[1] > r.heard[0], f"같은 장치로 이어짐 {r.heard}", r)
    return f"정지 전 {r.heard[0]:.0f}초, 뒤 {r.heard[1]:.0f}초"


@test
def route_change(n):
    # 듣는 중에 이어폰을 꽂으면 BananaOS가 /etc/asound.conf를 새 파일로 바꾼다. 방송은 이어진 채 소리 장치만 새로 연다
    notes = []
    for kind, path in (("radio", "radio.mp3"), ("tv", "tv480/live.m3u8")):
        name = f"{n}-{kind}"
        etc = os.path.join(WORK, name + "-etc")
        os.makedirs(etc)
        for f in ("hosts", "nsswitch.conf", "passwd", "ld.so.cache"):
            shutil.copy("/etc/" + f, etc)
        conf, sound, cut = os.path.join(etc, "asound.conf"), os.path.join(WORK, name, "sound.raw"), []

        def plug():
            with open(conf + ".new", "w") as f:
                f.write("# 이어폰\n")
            end = time.time() + 60
            while time.time() < end and not (os.path.exists(sound) and os.path.getsize(sound) > 2 * 4 * 48000):
                time.sleep(0.02)
            os.replace(conf + ".new", conf)
            t = time.time()
            last = os.path.getsize(sound)
            while time.time() < end:
                size = os.path.getsize(sound)
                if size < last:     # 장치를 새로 열면 녹음이 처음부터 다시 써진다
                    cut.append(time.time() - t)
                    return
                last = size
                time.sleep(0.01)
        with open(conf, "w") as f:
            f.write("# 스피커\n")
        th = threading.Thread(target=plug, daemon=True)
        th.start()
        r = Run(name, **{kind: [("x", H.format(name) + path)]}, script="A,wait:9000,state,wait:2500,state", audio="disk", etc=etc)
        need(r.seq() == ["connecting", "playing"] and [s["st"] for s in r.states] == ["playing"] * 2, "방송이 끊기지 않음", r)
        need(len(cut) == 1, "소리 장치를 새로 열지 않음", r)
        need(r.heard[1] > r.heard[0] + 1, f"새 장치로 이어지지 않음 {r.heard}", r)
        need(kind == "radio" or int(r.states[1]["frames"]) > int(r.states[0]["frames"]) + 25, "그림이 멈춤", r)
        notes.append(f"{kind} {cut[0]:.1f}초 뒤 새 장치")
    return ", ".join(notes)


# ---- 빠른 전환과 취소 ----
@test
def switch10(n):
    # 02번 채널은 아직 열리는 중에도 바꾼다. 소리 높이로 무엇이 나왔는지 확인한다
    go = "".join(f"Select,R,A,wait:{a},Select,L,A,wait:{b}," for a, b in ((50, 900), (700, 50), (50, 50), (1200, 1200), (50, 50), (900, 50), (50, 700), (50, 50), (50, 50), (50, 50)))
    r = Run(n, tv=[("t", H.format(n) + "tv360/live.m3u8")], radio=[("r", H.format(n) + "radio.mp3")], script="A,wait:1500," + go + "Select,R,A,wait:5000,state,Select,L,A,wait:5000,state", audio="disk")
    need([(s["st"], s["ch"]) for s in r.states] == [("playing", "radio:r"), ("playing", "tv:t")], "마지막 선택만 남음", r)
    t = tones(os.path.join(r.dir, "sound.raw"))
    runs = []
    for x in t:
        if x and (not runs or runs[-1][0] != x):
            runs.append([x, 0])
        if x:
            runs[-1][1] += 1
    mixed = sum(c for x, c in runs if len(x) > 1)
    # 0.1초 창 하나에 바뀌는 순간이 걸릴 수는 있어도 두 소리가 이어지면 안 된다
    need(all(c <= 1 for x, c in runs if len(x) > 1), f"두 방송 소리가 겹침 {runs}", r)
    long = [(x[0], c) for x, c in runs if len(x) == 1 and c >= 30]
    need(long[-2:] and [x for x, _ in long[-2:]] == [880, 440], f"마지막 두 구간 {runs}", r)
    return f"소리 구간 {len(runs)}개, 경계에 걸린 창 {mixed}개"


@test
def cancel(n):
    r = Run(n, tv=[("t", H.format(n) + "hang"), ("u", H.format(n) + "tv360/live.m3u8")], script="A,wait:1000,state,B,wait:200,state,B,Down,A,wait:3000,state,wait:12000,state")
    need([(s["st"], s["ch"]) for s in r.states] == [("connecting", "tv:t"), ("stopped", "tv:t"), ("playing", "tv:u"), ("playing", "tv:u")], "취소 뒤 다른 방송", r)


@test
def cancel_retry(n):
    r = Run(n, tv=[("t", H.format(n) + "503"), ("u", H.format(n) + "tv360/live.m3u8")], script="A,wait:1000,state,Select,Down,A,wait:9000,state")
    # BA_SLOW로 기다림을 늘리면 확인하는 때가 2초 뒤의 재시도와 겹친다. 대기 중과 다시 연결 중 모두 재시도 중이다
    first, last = r.states
    need(first["st"] in ("waiting", "connecting") and first["ch"] == "tv:t" and (last["st"], last["ch"]) == ("playing", "tv:u"), "재시도 중 다른 방송", r)
    # 바꾸기 전에 화면에 나온 연결 횟수보다 많이 요청하지 않는다(연결을 시작하자마자 바꾸면 요청 전에 취소된다). 바꾼 뒤의 요청은 한 번도 없어야 한다
    old, new = r.requests("GET /c/" + n + "/503"), r.requests("GET /c/" + n + "/tv360")
    need(1 <= len(old) <= sum(m[1:3] == ("connecting", "tv:t") for m in r.moves) and float(old[-1][0]) < float(new[0][0]), "이전 재시도가 되살아나지 않음", r)


@test
def suspend(n):
    r = Run(n, radio=[("r", H.format(n) + "radio.mp3")], script="A,wait:2500,state,suspend,wait:3000,state,A,wait:2500,state")
    need([s["st"] for s in r.states] == ["playing", "stopped", "playing"], "절전 뒤 자동 재생 없음", r)


@test
def quit_hang(n):
    r = Run(n, tv=[("t", H.format(n) + "hang")], script="X,A,wait:60000", kill=4 * SLOW)
    need(r.code == 0 and r.took < 3 * SLOW, f"연결 중 종료 {r.took:.1f}초 코드 {r.code}", r)
    with open(os.path.join(r.dir, "state.json"), encoding="utf-8") as f:
        need("tv:t" in f.read(), "즐겨찾기 저장", r)
    return f"{r.took:.1f}초에 종료"


# ---- 장애 ----
def failure(name, path, want, count=1, tv=True, part=None, wait=2500):
    def f(n):
        url = path if "://" in path else H.format(n) + path
        item = [("t", url.replace("{n}", n))]
        r = Run(n, tv=item if tv else (), radio=() if tv else item, script=f"A,wait:{wait},state")
        need(r.states[-1]["st"] == "failed" and r.states[-1]["err"] == want, f"기대 {want}", r)
        got = len(r.requests("GET /c/" + n + "/" + (part or path)))
        if count is not None:
            need(got == count, f"요청 {got}회, 기대 {count}회", r)
        return f"{want}, 요청 {got}회"
    f.__name__ = name
    TESTS.append(f)


failure("denied_403", "403", "denied")
failure("missing_404", "404", "not-found")
failure("html_page", "html", "unsupported", tv=False)
failure("gzip_broken", "gz-broken.m3u8", "unsupported")
failure("nested_403", "nested-403.m3u8", "denied", count=None, wait=9000)
failure("refused_port", "http://localhost:8399/c/{n}/x", "network", count=0, wait=11000)
failure("server_503", "503", "network", count=3, wait=11000)
failure("tls_wrong_name", f"https://localhost:8392/c/{{n}}/radio.mp3", "tls", count=0, tv=False, wait=6000)
failure("tls_unknown_ca", f"https://localhost:8393/c/{{n}}/radio.mp3", "tls", count=0, tv=False, wait=6000)
failure("tls_expired", f"https://localhost:8394/c/{{n}}/radio.mp3", "tls", count=0, tv=False, wait=6000)
failure("tls_ip_host", f"https://127.0.0.1:8391/c/{{n}}/radio.mp3", "tls", count=0, tv=False, wait=6000)
failure("redirect_file", "to-file.mp3", "bad-address", count=1, tv=False)
failure("redirect_ftp", "to-ftp.mp3", "bad-address", count=1, tv=False)
failure("nested_file", "nested-file.m3u8", "bad-address", count=1)


def tls_nested(name, path, port):
    def f(n):
        r = Run(n, tv=[("t", H.format(n) + path)], radio=(), script="A,wait:4000,state")
        need(r.states[-1]["st"] == "failed" and r.states[-1]["err"] == "tls", "잘못된 인증서의 조각을 거부", r)
    f.__name__ = name
    TESTS.append(f)


tls_nested("nested_bad_https", "nested-bad-https.m3u8", 8393)


# ---- 채널 목록의 주소 ----
def lists(r):
    return re.findall(r"^\d+\.\d+ list (.*)$", r.out, re.M)


@test
def list_play(n):
    """목록의 주소를 채널로 넣고 재생하면 목록으로 받고, 그 안의 채널을 정해진 머리글로 연다"""
    r = Run(n, tv=[("t", H.format(n) + "list.m3u")], script="A,wait:3000,state,shot:list,A,wait:4000,state,Select,wait:300,Down,A,wait:3000,state")
    need(lists(r) == ["1 channels=2"], f"목록을 받음 {lists(r)}", r)
    s = [(x["st"], x.get("ch", "")) for x in r.states]
    need(s == [("idle", ""), ("playing", "tv:One.kr@SD"), ("playing", "tv:Two.jp@SD")], f"목록의 채널을 재생 {s}", r)
    text = r.out + "".join(open(os.path.join(r.dir, f), encoding="utf-8").read() for f in ("state.json", "tv.m3u"))
    need("localhost" not in r.out and text.count("list.m3u") == 1 and os.path.getsize(os.path.join(r.dir, "list-1.m3u")) > 300, "주소는 기록에 없고 tv.m3u는 그대로", r)


@test
def spare_address(n):
    """The same channel on two downloaded lists: it shows once, and the other list's address plays when the first one is gone"""
    url = H.format(n)
    r = Run(n, script="wait:300,A,wait:4000,state,Select,Down,A,wait:3500,state", files={
        "lists.json": json.dumps({"version": 1, "lists": [{"id": i, "kind": "tv", "url": f"http://localhost:8390/{i}.m3u", "name": ""} for i in (1, 2)]}),
        "list-1.m3u": f'#EXTM3U\n#EXTINF:-1 tvg-id="A.kr@SD",A\n{url}404\n#EXTINF:-1 tvg-id="B.kr@SD",B\n{url}tv360/live.m3u8\n',
        "list-2.m3u": f'#EXTM3U\n#EXTINF:-1 tvg-id="A.kr",A\n{url}tv360/live.m3u8?2\n#EXTINF:-1 tvg-id="C.kr",B\n{url}tv360/live.m3u8\n'})
    need([s["st"] for s in r.states] == ["playing"] * 2 and r.states[0]["ch"] == "tv:A.kr@SD" and r.states[1]["ch"] == "tv:B.kr@SD", "both play, under the first list's IDs", r)
    need(len(r.requests("/404")) == 1, "the missing address is asked for once", r)
    return f"the other address played {r.moves[1][0] - r.moves[0][0]:.2f} s after the first one was tried"


@test
def list_big(n):
    r = Run(n, tv=[("t", H.format(n) + "big.m3u")], script="A,wait:9000,state,Y,wait:300,state")
    need(lists(r) == ["1 channels=11500"], f"큰 목록 {lists(r)}", r)
    t = [float(m) for m in re.findall(r"^(\d+\.\d+) (?:connecting|list)", r.out, re.M)]
    need(t[1] - t[0] < 8, f"오래 걸림 {t[1] - t[0]:.1f}초", r)
    return f"11,500개를 {t[1] - t[0]:.1f}초에"


def list_bad(name, want):
    def f(n):
        r = Run(n, tv=[("t", H.format(n) + "list-" + name)], script="A,wait:5000,state")
        need(lists(r) == [want] and r.states[-1]["st"] == ("idle" if "channels" in want else "failed"), f"{lists(r)}", r)
        need(os.path.exists(os.path.join(r.dir, "list-1.m3u")) == ("channels" in want) and not os.path.exists(os.path.join(r.dir, "list-new.m3u")), "남은 파일", r)
        return want
    f.__name__ = "list_" + name
    TESTS.append(f)


list_bad("https", "1 channels=2")
list_bad("tls", "0 tls")
list_bad("file", "0 bad-address")
list_bad("403", "0 denied")
list_bad("cut", "0 network")
list_bad("chunk", "1 channels=500")
list_bad("part", "0 network")
list_bad("half", "0 network")
list_bad("open", "1 channels=500")
list_bad("huge", "0 unsupported")
list_bad("gz", "1 channels=500")
list_bad("gz0", "1 channels=500")
list_bad("gzcut", "0 network")
list_bad("gzbad", "0 unsupported")


@test
def list_quit(n):
    r = Run(n, tv=[("t", H.format(n) + "list-slow")], script="A,wait:60000", kill=4 * SLOW)
    need(r.code == 0 and r.took < 3 and not lists(r) and not os.path.exists(os.path.join(r.dir, "list-1.m3u")), f"목록을 받는 중에 바로 끝남 {r.took:.1f}초", r)
    return f"{r.took:.2f}초 만에 종료"


@test
def scheme_upper(n):
    r = Run(n, radio=[("r", f"HTTPS://localhost:8391/c/{n}/radio.mp3")], script="A,wait:3000,state")
    need(r.states[-1]["st"] == "playing" and r.requests("8391 GET"), "대문자 HTTPS도 암호화된 채로 연결", r)


@test
def redirect_bad_https(n):
    r = Run(n, radio=[("r", H.format(n) + "to-bad-https.mp3")], script="A,wait:2500,state")
    need(r.states[-1]["st"] == "failed" and r.states[-1]["err"] == "tls", "리디렉션한 곳의 인증서도 검증", r)


@test
def https_ok(n):
    r = Run(n, radio=[("r", S.format(8391, n) + "radio.mp3")], script="A,wait:3000,state")
    need(r.states[-1]["st"] == "playing", "정상 HTTPS", r)


@test
def https_redirect_ok(n):
    r = Run(n, radio=[("r", H.format(n) + "to-https.mp3")], script="A,wait:3000,state")
    need(r.states[-1]["st"] == "playing", "HTTPS로 옮긴 방송", r)


@test
def https_nested_ok(n):
    r = Run(n, tv=[("t", H.format(n) + "nested-good-https.m3u8")], script="A,wait:4000,state")
    need(r.states[-1]["st"] == "playing", "HTTPS 조각", r)


@test
def redirect_hls(n):
    r = Run(n, tv=[("t", H.format(n) + "to-hls.m3u8")], script="A,wait:4000,state")
    need(r.states[-1]["st"] == "playing", "옮긴 HLS의 상대 주소", r)


@test
def drop_once(n):
    r = Run(n, radio=[("r", H.format(n) + "drop.mp3")], script="A,wait:15000,state")
    need(r.seq()[:2] == ["connecting", "playing"] and r.states[-1]["st"] == "playing" and len(r.requests("GET")) == 2, "끊긴 뒤 한 번에 다시 연결", r)
    return " → ".join(r.seq())


@test
def stall_once(n):
    r = Run(n, radio=[("r", H.format(n) + "stall.mp3")], script="A,wait:24000,state")
    need("waiting:stalled" in r.seq() and r.states[-1]["st"] == "playing", "멈춘 방송을 다시 연결", r)
    return " → ".join(r.seq())


@test
def always_short(n):
    r = Run(n, radio=[("r", H.format(n) + "short.mp3")], script="A,wait:28000,state")
    need(r.states[-1]["st"] == "failed" and len(r.requests("GET")) == 3, "두 번만 재시도", r)
    return " → ".join(r.seq())


@test
def hang_timeout(n):
    r = Run(n, tv=[("t", H.format(n) + "hang")], script="A,wait:46000,state")
    need(r.states[-1]["st"] == "failed" and r.states[-1]["err"] == "timeout", "12초 제한과 재시도 두 번", r)
    t = [m[0] for m in r.moves]
    need(abs(t[1] - t[0] - 12) < 0.6 and abs(t[2] - t[1] - 2) < 0.6 and abs(t[4] - t[3] - 5) < 0.6, f"간격 {t}", r)
    return " ".join(f"{b - a:.1f}" for a, b in zip(t, t[1:])) + "초 간격"


@test
def no_leak(n):
    r = Run(n, tv=[("t", H.format(n) + "404?token=SECRET123")], radio=[("r", H.format(n) + "403?token=SECRET123")], script="A,wait:1500,Select,R,A,wait:1500,state")
    text = r.out + open(os.path.join(r.dir, "state.json"), encoding="utf-8").read()
    need("SECRET" not in text and "http" not in text, "기록과 상태 파일에 주소가 없음", r)


def main():
    server = subprocess.Popen([sys.executable, os.path.join(HERE, "stream_server.py"), MEDIA, os.path.join(WORK, "server")], stdout=subprocess.PIPE)
    if b"\n" not in server.stdout.readline():
        sys.exit("시험 서버를 띄우지 못함")
    picked = [t for t in TESTS if not ONLY or any(o in t.__name__ for o in ONLY)]
    # 오래 기다리는 것부터 시작해야 전체가 빨리 끝난다
    first = ("hang_timeout", "tv_loop", "always_short", "stall_once", "switch10")
    picked.sort(key=lambda t: first.index(t.__name__) if t.__name__ in first else 99)
    bad = 0
    # 초당 그림 수나 소리 시각을 재는 시험은 다른 시험에 밀리지 않게 먼저 따로 돌린다
    timed = [t for t in picked if t.__name__ in ("tv_hls", "av_sync", "radio_mp3")]
    rest = [t for t in picked if t not in timed]

    def one(t):
        try:
            return t, None, t(t.__name__)
        except Exception as e:
            return t, e, None
    try:
        for group, jobs in ((timed, 3), (rest, int(os.environ.get("BA_JOBS", "10")))):
            pool = concurrent.futures.ThreadPoolExecutor(jobs)
            for t, e, note in pool.map(one, group):
                print(f"{'실패' if e else '통과'} {t.__name__}" + (f"  {type(e).__name__ if not isinstance(e, AssertionError) else ''}{e}" if e else f"  {note}" if note else ""), flush=True)
                bad += bool(e)
    finally:
        server.kill()
    print(f"{len(picked)}개 중 {bad}개 실패")
    if bad or os.environ.get("BA_KEEP"):
        print("기록:", WORK)
    else:
        shutil.rmtree(WORK)
    return bool(bad)


sys.exit(main())
