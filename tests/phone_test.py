#!/usr/bin/env python3
"""채널 추가 화면을 연 진짜 프로그램에 HTTP로 접속해 본다. 창과 소리는 dummy, 방송은 모의 재생기.
   python3 tests/phone_test.py <banana-air>"""
import concurrent.futures, http.client, os, re, shutil, socket, subprocess, sys, tempfile, threading, time

BIN = os.path.abspath(sys.argv[1])
HERE = os.path.dirname(os.path.abspath(__file__))
B = "----phone7x"
SLOW = float(os.environ.get("BA_SLOW", 1))    # 메모리 검사 빌드처럼 느린 프로그램이면 3쯤


class Run:
    """script를 돌리면서 state 줄을 읽는다"""
    def __init__(self, script, lists=True, lang=None):
        self.dir = tempfile.mkdtemp(prefix="banana-air-phone-")
        if lists:
            for f in ("tv.m3u", "radio.m3u"):
                shutil.copy(os.path.join(HERE, "lists", f), self.dir)
        self.p = subprocess.Popen([BIN, "--mock", "--dir", self.dir, "--script", script], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy"))
        self.lines, self.cv = [], threading.Condition()
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        for l in self.p.stdout:
            with self.cv:
                self.lines.append(l.decode("utf-8", "replace").rstrip())
                self.cv.notify_all()
        with self.cv:
            self.lines.append(None)
            self.cv.notify_all()

    def state(self, n, wait=20):
        """n번째(0부터) state 줄"""
        end = time.time() + wait
        with self.cv:
            while True:
                s = [l for l in self.lines if l and l.startswith("state ")]
                if len(s) > n:
                    return dict(re.findall(r'(\w+)=("[^"]*"|\S*)', s[n]), st=s[n].split()[1])
                assert None not in self.lines and time.time() < end, "state가 없다\n" + "\n".join(l for l in self.lines if l)
                self.cv.wait(0.2)

    def url(self, n=0):
        u = self.state(n)["phone"]
        m = re.fullmatch(r"http://([\d.]+):(\d+)/([2-9a-z]{8})", u)
        assert m, "주소: " + u
        return m[1], int(m[2]), "/" + m[3]

    def ports(self):
        """이 프로그램이 지금 듣고 있는 포트. 접속해 보는 것만으로는 같은 포트를 이어받은 다른 프로그램과 가릴 수 없다"""
        fd = f"/proc/{self.p.pid}/fd/"
        mine = set()
        for f in os.listdir(fd):
            try:
                mine.add(os.readlink(fd + f))
            except FileNotFoundError:
                pass
        rows = [l.split() for t in ("tcp", "tcp6") for l in open(f"/proc/{self.p.pid}/net/{t}").readlines()[1:]]
        return {int(c[1].rsplit(":", 1)[1], 16) for c in rows if c[3] == "0A" and f"socket:[{c[9]}]" in mine}

    def done(self):
        code = self.p.wait(30)
        time.sleep(0.1)
        text = "\n".join(l for l in self.lines if l)
        log = os.path.join(self.dir, "state.json")
        self.saved = open(log, encoding="utf-8").read() if os.path.exists(log) else ""
        return code, text

    def file(self, name):
        p = os.path.join(self.dir, name)
        return open(p, encoding="utf-8").read() if os.path.exists(p) else None

    def __enter__(self): return self

    def __exit__(self, *a):
        if self.p.poll() is None:
            self.p.kill()
        shutil.rmtree(self.dir, ignore_errors=True)


def ask(at, method, path, fields=None, headers=None):
    c = http.client.HTTPConnection(at[0], at[1], timeout=10)
    body, h = None, dict(headers or {})
    if fields is not None:
        body = b"".join(f'--{B}\r\nContent-Disposition: form-data; name="{k}"{"; filename=" + chr(34) + "a.m3u" + chr(34) if k == "file" else ""}\r\n\r\n'.encode() + (v if isinstance(v, bytes) else v.encode()) + b"\r\n"
                        for k, v in fields) + f"--{B}--\r\n".encode()
        h["Content-Type"] = "multipart/form-data; boundary=" + B
    c.request(method, path, body, h)
    r = c.getresponse()
    out = r.status, r.read().decode("utf-8"), dict(r.getheaders())
    c.close()
    return out


def raw(at, data, wait=10):
    s = socket.create_connection(at[:2], timeout=wait)
    s.sendall(data)
    out = b""
    try:
        while True:
            b = s.recv(65536)
            if not b:
                break
            out += b
    except (ConnectionResetError, socket.timeout):
        pass
    s.close()
    return out


OPEN = "A,wait:900,Select,Start,Down,Down,A,A,wait:300,state,"


def add_and_play():
    """하나 넣고, 파일을 올리고, 닫은 뒤 A로 바로 재생"""
    with Run(OPEN + "wait:3000,state,B,state,A,wait:900,state") as r:
        at = r.url()
        assert r.state(0)["st"] == "playing"
        s, page, h = ask(at, "GET", at[2])
        assert s == 200 and "<script" not in page and h["Cache-Control"] == "no-store" and "default-src 'none'" in h["Content-Security-Policy"], h
        s, _, h = ask(at, "POST", at[2] + "/add", [("kind", "radio"), ("url", "http://p.invalid/fm"), ("name", "새 방송"), ("group", "")])
        assert s == 303 and h["Location"] == at[2], h
        s, page, _ = ask(at, "GET", at[2])
        assert "새 방송" in page and 'class="note"' in page and 'value="radio" checked' in page
        big = "#EXTM3U\n" + "".join(f'#EXTINF:-1 tvg-id="z{i}" group-title="Z",Z {i} {"가" * 60}\nhttp://p.invalid/z{i}\n' for i in range(9000))
        t = time.time()
        s, _, _ = ask(at, "POST", at[2] + "/list", [("kind", "tv"), ("file", big), ("text", "")])
        took = time.time() - t
        assert s == 303 and took < 3 * SLOW, took
        s, page, _ = ask(at, "GET", at[2])
        assert "9000" in page and page.count("/delete") == 300 and "바다 TV" in page, page[:300]
        st = r.state(2)
        assert r.state(1)["st"] == "playing" and r.state(1)["ch"] == "tv:sea", "추가하는 동안 방송은 그대로"
        assert st["modal"] == "0" and st["tab"] == "0" and st["phone"] == "", st
        assert r.state(3)["st"] == "playing" and r.state(3)["ch"] == "tv:z0", r.state(3)
        code, out = r.done()
        assert code == 0 and "p.invalid" not in out and "p.invalid" not in r.saved and at[2] not in out.replace("phone=http://%s:%d%s " % at, ""), out
        assert "새 방송\nhttp://p.invalid/fm" in r.file("phone-radio.m3u")
        assert r.file("tv.m3u") == open(os.path.join(HERE, "lists", "tv.m3u"), encoding="utf-8").read()


def closed_when_hidden():
    """화면을 닫으면 접속을 받지 않고, 다시 열면 번호가 바뀐다"""
    with Run(OPEN + "wait:900,B,wait:300,state,wait:3000,Start,Down,Down,A,A,wait:300,state,wait:2000,suspend,wait:300,state,wait:3000") as r:
        at = r.url()
        assert r.ports() == {at[1]}
        idle = socket.create_connection(at[:2], timeout=5)
        assert r.state(1)["phone"] == ""
        assert r.ports() == set(), "닫힌 뒤에도 접속을 받는다"
        idle.settimeout(2)
        try:
            assert idle.recv(1) == b""
        except ConnectionResetError:
            pass
        again = r.url(2)
        assert again[2] != at[2]
        assert ask(again, "GET", at[2])[0] == 404 and ask(again, "GET", again[2])[0] == 200
        assert r.state(3)["phone"] == "" and r.state(3)["modal"] == "0"
        assert r.ports() == set(), "절전 뒤에도 접속을 받는다"


def wrong_requests():
    """번호가 틀린 요청, 깨진 요청, 너무 큰 요청"""
    with Run(OPEN + "wait:9000,state") as r:
        at = r.url()
        f = [("kind", "tv"), ("url", "http://p.invalid/x")]
        for p in ("/", "/favicon.ico", at[2][:-1], at[2] + "x", "/" + "a" * 8 + "/add"):
            s, page, _ = ask(at, "GET", p)
            assert s == 404 and at[2] not in page, p
            assert ask(at, "POST", p, f)[0] == 404, p
        assert b" 400 " in raw(at, b"\x16\x03\x01\x02\x00\x01", 3)[:20]        # https로 연 경우. 기다리지 않고 답한다
        assert b" 400 " in raw(at, b"GET /" + b"a" * 40000 + b" HTTP/1.1\r\n\r\n")[:20]
        path = at[2].encode()
        assert b" 413 " in raw(at, b"POST " + path + b"/list HTTP/1.1\r\nContent-Length: 5000000\r\n\r\n")[:20]
        s, page, _ = ask(at, "POST", at[2] + "/list", [("kind", "tv"), ("file", b"x" * (6 << 20))])
        assert s == 413 and "4 MB" in page
        out = raw(at, b"POST " + path + b"/add HTTP/1.1\r\nExpect: 100-continue\r\nContent-Length: 2\r\n\r\nhi")
        assert b" 200 OK" in out[:40] or b" 303 " in out[:60], out[:80]
        s, page, _ = ask(at, "POST", at[2] + "/list", [("kind", "tv"), ("file", bytes(range(256)) * 50)])
        assert s == 200 and "note bad" in page
        s, page, h = ask(at, "HEAD", at[2])
        assert s == 200 and page == "" and int(h["Content-Length"]) > 1000
        assert ask(at, "GET", at[2])[0] == 200
        assert r.file("phone-tv.m3u") is None


def slow_big_upload():
    """너무 큰 파일을 느리게 보내도 끊지 않고 이유를 보여 준다"""
    with Run(OPEN + "wait:9000,state") as r:
        at = r.url()
        s = socket.create_connection(at[:2], timeout=5)
        size = 12 << 20
        s.sendall(f"POST {at[2]}/list HTTP/1.1\r\nContent-Type: multipart/form-data; boundary={B}\r\nContent-Length: {size}\r\n\r\n".encode())
        block = b"x" * (120 << 10)
        for i in range(size // len(block)):
            s.sendall(block)
            time.sleep(0.04)
        got = b""
        while (b := s.recv(65536)):
            got += b
        assert b" 413 " in got[:20] and b"4 MB" in got


def slow_and_many():
    """느리거나 말이 없는 접속이 많아도 화면은 움직이고 새 접속을 받는다"""
    with Run(OPEN + "wait:9000,state,B,state") as r:     # 바쁜 PC에서도 창이 열려 있는 동안 아래를 다 하도록 넉넉히
        at = r.url()
        quiet = [socket.create_connection(at[:2], timeout=5) for _ in range(30)]
        for s in quiet[-6:]:
            s.sendall(b"GET /")
        t = time.time()
        for _ in range(10):
            assert ask(at, "GET", at[2])[0] == 200
        assert time.time() - t < 2, time.time() - t
        with concurrent.futures.ThreadPoolExecutor(5) as pool:
            jobs = [pool.submit(ask, at, "POST", at[2] + "/add", [("kind", "tv"), ("url", f"http://p.invalid/{i}")]) for i in range(5)]
            got = [j.result()[0] for j in jobs]
            assert got == [303] * 5, got
        s = socket.create_connection(at[:2], timeout=5)
        for b in f"GET {at[2]} HTTP/1.1\r\n\r\n".encode():
            s.sendall(bytes([b]))
            time.sleep(0.005)
        got = s.recv(100)
        assert b"200 OK" in got, got
        a, b, c = r.state(0), r.state(1), r.state(2)
        assert int(b["frames"]) >= int(a["frames"]) and c["modal"] == "0", (a, b, c)
        assert r.file("phone-tv.m3u").count("http://") == 5


def first_run():
    """빈 카드: A로 열어 넣고 닫으면 목록이 나온다. 다시 켜도 남는다"""
    with Run("A,A,wait:300,state,wait:1500,B,state,A,wait:900,state", lists=False) as r:
        at = r.url()
        assert ask(at, "POST", at[2] + "/list", [("kind", "radio"), ("text", '#EXTINF:-1 tvg-id="one",하나\nhttp://p.invalid/1')])[0] == 303
        assert r.state(1)["tab"] == "1" and r.state(2)["ch"] == "radio:one" and r.state(2)["st"] == "playing", r.state(2)
        assert r.done()[0] == 0
        out = subprocess.run([BIN, "--mock", "--dir", r.dir, "--script", "state"], capture_output=True, timeout=30,
                             env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")).stdout.decode()
        assert "ch=radio:one" in out, out


def list_address():
    """목록의 주소를 넣으면 받는 동안 기다리는 페이지가 나오고, 다 받으면 결과가 나온다"""
    with Run(OPEN + "wait:11000,B,wait:300,state") as r:
        at = r.url()

        def wait_page():
            """기다리는 페이지가 끝날 때까지 다시 연다. 그동안 본 횟수와 마지막 페이지"""
            seen, end = 0, time.time() + 8 * SLOW
            while True:
                s, page, _ = ask(at, "GET", at[2])
                assert s == 200 and time.time() < end, page[:400]
                if 'http-equiv="refresh"' not in page:
                    return seen, page
                assert "<textarea" not in page and at[2] + "/stop" in page
                seen += 1
                time.sleep(0.3)
        url = "https://iptv-org.github.io/iptv/index.m3u"
        assert ask(at, "POST", at[2] + "/add", [("kind", "tv"), ("url", url), ("name", ""), ("group", "")])[0] == 303
        seen, page = wait_page()
        assert seen and "iptv-org" in page and "note bad" not in page and 'class="note"' in page and url not in page and at[2] + "/refresh" in page, page[:900]
        assert r.file("list-1.m3u").count("#EXTINF") == 5 and url in r.file("lists.json") and r.file("phone-tv.m3u") is None
        assert 'class="note"' not in ask(at, "GET", at[2])[1]
        assert ask(at, "POST", at[2] + "/add", [("kind", "tv"), ("url", "http://offline.invalid/my.m3u"), ("name", "거실")])[0] == 303
        seen, page = wait_page()
        assert "note bad" in page and "http://offline.invalid/my.m3u" in page and "거실" in page, page[:900]
        assert ask(at, "POST", at[2] + "/refresh", [("id", "1")])[0] == 303
        assert ask(at, "POST", at[2] + "/stop", [])[0] == 303
        assert 'http-equiv="refresh"' not in ask(at, "GET", at[2])[1]
        assert ask(at, "POST", at[2] + "/drop", [("id", "1")])[0] == 303
        assert r.file("list-1.m3u") is None and "iptv-org" not in r.file("lists.json")
        code, out = r.done()
        assert code == 0 and "iptv-org" not in out and " list 1 channels=5" in out and " list 0 network" in out, out


def port_taken():
    """8090을 다른 프로그램이 쓰고 있으면 옆 번호로 연다"""
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    try:
        s.bind(("0.0.0.0", 8090))
        s.listen()
    except OSError:
        pass
    with Run(OPEN + "wait:800") as r:
        at = r.url()
        assert at[1] != 8090, "8090이 비어 있었음"
        assert ask(at, "GET", at[2])[0] == 200
    s.close()


tests = [add_and_play, closed_when_hidden, wrong_requests, slow_big_upload, slow_and_many, first_run, list_address]
bad = 0
with concurrent.futures.ThreadPoolExecutor(7) as pool:
    jobs = [(f.__name__, pool.submit(f)) for f in tests]
    concurrent.futures.wait([j for _, j in jobs])
    jobs.append((port_taken.__name__, pool.submit(port_taken)))      # 다른 시험이 8090을 잡았다 놓지 않을 때 한다
    for name, j in jobs:
        e = j.exception()
        bad += bool(e)
        print(f"{'실패' if e else '통과'} {name}" + (f"  {type(e).__name__}: {e}" if e else ""), flush=True)
print(f"{len(jobs)}개 중 {bad}개 실패")
sys.exit(bool(bad))
