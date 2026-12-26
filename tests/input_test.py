"""버튼과 터치를 SDL 이벤트로 넣어 확인한다. 모의 재생기를 쓰고 두 해상도를 함께 돌린다.

사용: python3 tests/input_test.py <banana-air 실행 파일>
"""
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time

BIN, HERE = sys.argv[1], os.path.dirname(os.path.abspath(__file__))
SIZES = (("640x480", 1.0), ("1024x768", 1.6))
pace = 1  # 기다리는 시간의 배수


def run(size, script, lists=True, home=None, env={}):
    """home을 주면 그 폴더로 켜고 지우지 않는다. shot으로 찍은 그림도 그곳에 남는다"""
    d = home or tempfile.mkdtemp(prefix="banana-air-input-")
    if lists:
        for f in ("tv.m3u", "radio.m3u"):
            shutil.copy(os.path.join(HERE, "lists", f), d)
    script = re.sub(r"(wait:|hold:\w+:)(\d+)", lambda m: m[1] + str(int(m[2]) * pace), script)
    p = subprocess.run([BIN, "--mock", "--dir", d, "--size", size, "--shots", d, "--script", script], capture_output=True, timeout=60 * pace,
                       env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", **env))
    out = p.stdout.decode("utf-8", "replace")
    if not home:
        shutil.rmtree(d)
    st = [dict(re.findall(r'(\w+)=("[^"]*"|\S*)', l), st=l.split()[1]) for l in out.splitlines() if l.startswith("state ")]
    return st, out, p.returncode


def row(i, k, corner):
    """i번째 행 안쪽 귀퉁이의 창 픽셀 좌표. 별 자리는 뺀다"""
    x0, x1, y0, y1 = 4 * k, 563 * k, (112 + 48 * i) * k, (112 + 48 * (i + 1)) * k
    x, y = (x0, x1)[corner % 2], (y0 + 1, y1 - 2)[corner // 2]
    return f"px:{int(x)}:{int(-(-y // 1))}"


def rows_corners(size, k):
    ids = ["sea", "travel", "news", "cinema", "sports", "nature"]
    s = "".join(f"{row(i, k, c)},state,Select," for i in range(6) for c in range(4))
    st, out, _ = run(size, s)
    got = [x["ch"] for x in st]
    assert got == ["tv:" + n for n in ids for _ in range(4)], got


def star_and_scroll(size, k):
    st, out, _ = run(size, "A,wait:900,Select,state,tap:595:230,tap:595:280,state,drag:200:380:200:200,state,drag:595:380:595:300,state,tap:595:230,state")
    assert [x["ch"] for x in st] == ["tv:sea"] * 5 and all(x["st"] == "playing" for x in st), "별과 스크롤에 방송이 바뀜\n" + out
    assert [x["fav"] for x in st][:4] == ["0", "2", "2", "2"], "별\n" + out


def touch_only(size, k):
    s = ("tap:255:28,state,tap:200:136,wait:900,state,"                 # 라디오 탭, 첫 방송
         "tap:320:160,state,"                                          # 음량 막대 가운데
         "tap:560:234,wait:900,state,tap:78:234,wait:900,state,"        # 다음, 이전
         "tap:200:316,state,"                                          # 즐겨찾기
         "tap:320:234,state,tap:320:234,wait:900,state,"                # 정지, 다시 듣기
         "tap:78:316,state,"                                           # 목록
         "tap:385:28,state,tap:515:28,state,"                          # 즐겨찾기 탭, 최근 탭
         "tap:125:28,tap:540:84,state,tap:200:156,state,"               # TV 탭, 그룹 창, 두 번째 그룹
         "tap:548:422,state,tap:200:252,state,tap:568:36,state,"        # 메뉴, 목록 다시 읽기, 닫기
         "tap:548:422,tap:200:396,state,tap:434:292")                   # 메뉴의 종료, 종료 확인
    st, out, code = run(size, s + ",wait:3000,state")
    v = [(x["st"], x["ch"], x["screen"], x["tab"], x["modal"]) for x in st]
    assert v[0][3] == "1" and v[1][:3] == ("playing", "radio:bfm", "player"), out
    assert 48 <= int(st[2]["vol"]) <= 52, out
    assert v[3][1] == "radio:jazz" and v[4][1] == "radio:bfm" and st[5]["fav"] == "1", out
    assert v[6][0] == "stopped" and v[7][0] == "playing" and v[8][2] == "list" and v[9][3] == "2" and v[10][3] == "3", out
    assert v[11][4] == "2" and v[12][4] == "0", "그룹 창\n" + out
    assert v[13][4] == "1" and v[14][4] == "5" and v[15][4] == "0", "메뉴\n" + out
    assert v[16][4] == "6" and len(st) == 17 and code == 0, "터치로 종료\n" + out


def buttons_only(size, k):
    s = ("A,wait:900,state,Right,Right,Left,state,R,wait:900,state,L,wait:900,X,state,Select,state,hold:Down:3000,state,Left,state,"
         "L,state,R,Y,Down,A,state,Start,Down,Down,Down,Down,A,state,B,state,B,state,A,state,B,Right,A,wait:3000,state")
    st, out, code = run(size, s)
    assert st[0]["ch"] == "tv:sea" and st[1]["vol"] == "65" and st[2]["ch"] == "tv:travel" and st[3]["fav"] == "1", out
    assert st[4]["screen"] == "list" and int(st[5]["cursor"]) == 7 and int(st[6]["cursor"]) == 1, "길게 누르기와 쪽 넘기기\n" + out
    assert st[7]["tab"] == "3" and st[9]["modal"] == "4" and st[10]["modal"] == "0" and st[11]["modal"] == "6", out
    assert st[12]["modal"] == "0", "종료 확인의 기본은 취소\n" + out
    assert len(st) == 13 and code == 0, "버튼으로 종료\n" + out


def screen_off(size, k):
    st, out, _ = run(size, "A,wait:900,tap:443:438,tap:78:234,wait:200,state,tap:78:234,wait:900,state")
    assert st[0]["ch"] == "tv:sea", "꺼진 화면의 첫 터치는 켜기만 한다\n" + out
    assert st[1]["ch"] == "tv:kids" or st[1]["ch"] != "tv:sea", out


def empty(size, k):
    st, out, code = run(size, "state,tap:460:357,state,tap:180:419,state,tap:434:292,wait:2000,state", lists=False)
    assert len(st) == 3 and st[2]["modal"] == "6" and code == 0, out



def language(size, k):
    """기본은 영어. 재생 중에 버튼으로, 채널이 없을 때 터치로 바꾼다"""
    st, out, _ = run(size, "A,wait:900,state,Start,Down,Down,Down,Down,A,A,A,state,Right,state,Right,state,Left,state,B,B,Select,state")
    assert [x["lang"] for x in st] == ["en", "zh", "ko", "en", "ko", "ko"], out
    assert all(x["st"] == "playing" and x["ch"] == "tv:sea" for x in st), "언어를 바꿔도 방송은 그대로\n" + out
    st, out, _ = run(size, "state,tap:460:419,state,tap:200:300,state,tap:200:108,tap:200:108,state,tap:568:36,state,tap:568:36,state", lists=False)
    assert [x["modal"] for x in st] == ["0", "1", "4", "16", "4", "0"] and [x["lang"] for x in st] == ["en", "en", "en", "zh", "zh", "zh"], out


def theme(size, k):
    """테마를 바꾸면 두 화면을 바로 다시 그리고, 다시 켜도 같은 그림이 나온다"""
    d = tempfile.mkdtemp(prefix="banana-air-input-")
    w, h = map(int, size.split("x"))
    skip = int(49 * k)      # 위 화면의 머리글에는 시계가 있어 빼고 견준다

    def shot(name):
        out = []
        for side in ("top", "bottom"):
            b = open(os.path.join(d, f"{name}-{side}.bmp"), "rb").read()
            at = int.from_bytes(b[10:14], "little")
            out.append(b[at:at + (w * 3 + 3) // 4 * 4 * (h - skip)])     # BMP는 아래 줄부터 있다
        return out
    try:
        settings = "wait:4200,Start,Down,Down,Down,Down,A,Down,A,"
        # shot은 두 화면을 억지로 다시 그리므로, 스스로 다시 그리는지는 그림을 찍지 않고 센다
        st, out, _ = run(size, settings + "wait:300,state,Right,wait:300,state")
        assert all(int(st[1][n]) > int(st[0][n]) for n in ("top", "bottom")), "바꿔도 다시 그리지 않음\n" + out
        names = ["night", "dial", "wave", "black", "white"]
        steps = "".join(f"shot:{n},{'tap:200:108' if n == 'dial' else 'Right'},state," for n in names)
        st, out, _ = run(size, settings + steps + "shot:round,Left,wait:1500,state", home=d)
        assert [x["theme"] for x in st] == names[1:] + ["night", "white"] and all(x["modal"] == "17" for x in st), out
        live = {n: shot(n) for n in names}
        for side in (0, 1):
            assert len({live[n][side] for n in live}) == len(names), "바꿔도 화면이 그대로\n" + out
        assert shot("round") == live["night"], "한 바퀴 돌아온 화면이 처음과 다름\n" + out
        st, out, _ = run(size, "state," + settings + "shot:again", home=d)
        assert st[0]["theme"] == "white", "다시 켜면 테마가 돌아옴\n" + out
        assert shot("again") == live["white"], "바로 바꾼 화면과 다시 켠 화면이 다름\n" + out
    finally:
        shutil.rmtree(d)


def system_accent(size, k):
    with tempfile.TemporaryDirectory(prefix="banana-air-accent-") as d:
        conf = os.path.join(d, "settings.conf")
        with open(conf, "w") as f:
            f.write("accent = blue\naccent_text = light\n")
        env = dict(BANANA_SETTINGS=conf)
        display = "Start,Down,Down,Down,Down,A,Down,A,Down,"
        st, out, code = run(size, display + "shot:on,Left,shot:off,Right,shot:back,tap:200:156,shot:tap,state", home=d, env=env)
        assert code == 0 and st[0]["modal"] == "17", out
        st, out, code = run(size, display + "shot:again,A,shot:enabled,state", home=d, env=env)
        assert code == 0 and st[0]["modal"] == "17", out

        def cursor(name):
            with open(os.path.join(d, name + "-bottom.bmp"), "rb") as f:
                b = f.read()
            start, w, h = (int.from_bytes(b[i:i + 4], "little") for i in (10, 18, 22))
            row = start + (h - 1 - int(156 * k)) * ((w * 3 + 3) // 4 * 4)
            pos = row + int(400 * k) * 3
            return b[pos:pos + 3]

        assert cursor("on") == cursor("back") == cursor("enabled") == bytes.fromhex("e09f4a")
        assert cursor("off") == cursor("tap") == cursor("again") == bytes.fromhex("7bcfff")


def sound_output(size, k):
    with tempfile.TemporaryDirectory(prefix="banana-air-output-") as d:
        # Open from Settings by touch, then from the player. Back must respect both entry points.
        st, out, code = run(size, "R,A,wait:900,tap:560:318,tap:200:300,tap:200:204,state,tap:200:204,state,"
                           "tap:568:36,state,tap:568:36,state,tap:568:36,tap:300:112,state,B,state,"
                           "Start,Down,Down,Down,Down,A,Down,Down,A,Down,Down,A,Down,A,wait:1400,state,A,state", home=d)
        assert code == 0 and [s["modal"] for s in st] == ["18", "19", "18", "4", "19", "0", "20", "0"], out
        assert all(s["st"] == "playing" and s["ch"] == "radio:bfm" for s in st), out
        assert int(st[-2]["speakers"]) > 0 and st[-1]["out"] == '"Bedroom"', out
        st, out, code = run(size, "state,Start,Down,Down,Down,Down,A,Down,Down,A,Down,Down,A,Up,A,state", home=d)
        assert code == 0 and [s["out"] for s in st] == ['"Bedroom"', '"This device"'], out


def search(size, k):
    """방송을 켜 둔 채 버튼으로, 또 터치로 찾아서 재생한다"""
    def key(i):     # 자판의 i번째 글자. 숫자 다음이 ㄱ이다
        return f"tap:{50 + i % 10 * 60}:{244 + i // 10 * 44},"
    st, out, _ = run(size, "A,wait:900,Select,Start,A,state,Right,Right,Right,Right,Right,Right,A,state,Start,state,Start,X,state,"
                     + key(16) + key(22) + "state,tap:200:100,wait:900,state,Select,Start,A,"
                     + key(15) + key(11) + "tap:478:37,state," + key(11) + "Start,A,wait:900,state")
    assert [x["modal"] for x in st] == ["10"] * 5 + ["0", "10", "0"], out
    assert [x["find"] for x in st] == ['""', '"ㅅ"', '"ㅅ"', '""', '"ㅅㅍ"', '""', '"ㅂ"', '""'], out
    assert [x["letter"] for x in st[:4]] == ["10", "16", "-1", "16"] and int(st[1]["found"]) > 1 and st[4]["found"] == "1", out
    assert all(x["ch"] == "tv:sea" and x["st"] == "playing" for x in st[:5]), "찾는 동안 방송이 바뀜\n" + out
    assert st[5]["ch"] == "tv:sports" and st[5]["screen"] == "player" and st[7]["ch"] == "radio:bfm" and st[7]["tab"] == "1", out


def sleep_timer(size, k):
    """설정에서 켜고 끄기. 위 화면의 머리글에도 남은 시간이 나온다"""
    d = tempfile.mkdtemp(prefix="banana-air-input-")

    def head(name):     # 머리글에서 시계 왼쪽의 남은 시간 자리. BMP는 아래 줄부터 있다
        b = open(os.path.join(d, name + "-top.bmp"), "rb").read()
        at, w, h = (int.from_bytes(b[i:i + 4], "little") for i in (10, 18, 22))
        return [b[at + (h - 1 - y) * ((w * 3 + 3) // 4 * 4) + int(400 * k) * 3:][:int(140 * k) * 3] for y in range(int(4 * k), int(44 * k))]
    try:
        st, out, _ = run(size, "wait:4200,Start,Down,Down,Down,Down,A,Down,Down,A,Down,state,shot:off,Right,Right,state,shot:half,Left,state,shot:quarter,"
                         "tap:200:156,state,Left,Left,state,shot:again", home=d)
        assert [x["sleep"] for x in st] == ["0", "30", "15", "30", "0"] and all(x["modal"] == "18" for x in st), out
        off, half, quarter, again = map(head, ("off", "half", "quarter", "again"))
        assert off == again and off != half != quarter != off, "머리글의 남은 시간\n" + out
    finally:
        shutil.rmtree(d)


def volume_keys(size, k):
    """기기의 볼륨 버튼: BananaOS가 바꾼 파일을 읽어 잠깐 보여 준다. 켜기 전의 값과 밝기는 보이지 않는다"""
    d = tempfile.mkdtemp(prefix="banana-air-input-")
    osd = os.path.join(d, "sys", "run", "banana", "osd")
    os.makedirs(os.path.dirname(osd))

    def put(text):
        with open(osd + ".new", "w") as f:
            f.write(text + "\n")
        os.replace(osd + ".new", osd)

    def keys():
        for name, text in (("one", "volume 45"), ("two", "brightness 80"), ("three", "volume 0")):
            end = time.time() + 60
            while time.time() < end and not os.path.exists(os.path.join(d, name + "-bottom.bmp")):
                time.sleep(0.02)
            time.sleep(0.1)     # 그림을 다 쓴 뒤에 누른다
            put(text)
    try:
        put("volume 30")
        th = threading.Thread(target=keys, daemon=True)
        th.start()
        look = "wait:300,state," * 9
        st, out, _ = run(size, "state," * 7 + "shot:one," + look + "shot:two," + look + "shot:three," + look, home=d, env={"BANANA_AIR_SYS": os.path.join(d, "sys")})
        c = [x["card"] for x in st]
        # state는 느리게 다시 할 때도 늦어지지 않는다. 잘못 보인 카드가 사라지기 전에 본다
        assert c[:7] == ["-"] * 7, "켜기 전의 음량이 보임\n" + out
        c = c[6:]
        assert "device:45" in c[1:10] and c[9] == "-", "볼륨 버튼\n" + out
        assert c[10:19] == ["-"] * 9, "밝기는 음량이 아님\n" + out
        assert "device:0" in c[19:28] and c[27] == "-", "0%도 보인다\n" + out
        assert all(x["vol"] == "60" for x in st), "앱 음량은 그대로\n" + out
    finally:
        shutil.rmtree(d)


def fill(size, k):
    """16:9 방송을 꽉 채우기. 모의 방송은 둘레에 흰 테두리가 있고 줄무늬 하나가 원본 40픽셀(높이 480)이다"""
    d = tempfile.mkdtemp(prefix="banana-air-input-")

    def look(name):     # 위 화면의 (맨 윗줄이 흰지, 왼쪽 끝이 흰지, 줄무늬 너비, 위 테두리의 두께)
        b = open(os.path.join(d, name + "-top.bmp"), "rb").read()
        at, w, h = (int.from_bytes(b[i:i + 4], "little") for i in (10, 18, 22))

        def g(x, y):    # 초록. BMP는 아래 줄부터 있다
            return b[at + (h - 1 - y) * ((w * 3 + 3) // 4 * 4) + x * 3 + 1]
        m = h * 3 // 8
        step = [abs(g(x + 2, m) - g(x - 2, m)) for x in range(int(12 * k), w - int(12 * k))]
        edges = [i for i in range(6, len(step) - 6) if step[i] > 12 and step[i] == max(step[i - 6:i + 7]) and step[i] != step[i - 1]]
        gaps = sorted(q - p for p, q in zip(edges, edges[1:]))
        col = [g(w // 2, y) > 200 for y in range(h // 2)]
        return g(w // 2, 0) > 200, g(1, m) > 200, gaps[len(gaps) // 2] / k, sum(col) / k
    try:
        st, out, _ = run(size, "A,wait:4500,state,shot:fit,hold:Up:1200,wait:100,state,shot:cut,tap:128:438,wait:100,state,shot:back,Up,wait:3000,state", home=d)
        assert [x["fill"] for x in st] == ["0", "1", "0", "1"] and all(x["ch"] == "tv:sea" and x["st"] == "playing" for x in st), out
        fit, cut, back = look("fit"), look("cut"), look("back")
        assert fit[:2] == (False, True) and abs(fit[2] - 30) < 1.5 and abs(fit[3] - 3) < 1.5, f"원래 크기 {fit}"
        assert cut[:2] == (True, False) and abs(cut[2] - 40) < 1.5 and abs(cut[3] - 4) < 1.5, f"꽉 채우기 {cut}"
        assert back[:2] == fit[:2] and abs(back[2] - 30) < 1.5, f"되돌리기 {back}"
        st, out, _ = run(size, "state", home=d)
        assert st[0]["fill"] == "1", "다시 켜면 풀림\n" + out
    finally:
        shutil.rmtree(d)


tests = [f for f in (rows_corners, star_and_scroll, touch_only, buttons_only, screen_off, empty, language, theme, system_accent, sound_output, search, sleep_timer, volume_keys, fill)]
bad = 0
with concurrent.futures.ThreadPoolExecutor(6) as pool:
    jobs = [(f, size, k, pool.submit(f, size, k)) for f in tests for size, k in SIZES]
# PC가 바쁘면 앱이 정한 시간 안에 차례를 받지 못한다. 실패한 것만 하나씩, 네 배 느리게 다시 해서 진짜 고장과 가른다
pace = 4
for f, size, k, j in jobs:
    e, again = j.exception(), ""
    if e:
        try:
            f(size, k)
            e, again = None, " (느리게 다시 해서 통과)"
        except Exception as x:
            e = x
    bad += bool(e)
    print(f"{'실패' if e else '통과'} {f.__name__} {size}{again}" + (f"  {type(e).__name__}: {e}" if e else ""), flush=True)
print(f"{len(jobs)}개 중 {bad}개 실패")
sys.exit(bool(bad))
