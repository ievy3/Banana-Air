"""새 버전 받기와 넣기. 가짜 릴리스 서버로 실제 앱을 켜서 받고, 다시 켜면 바뀌는지 본다.

사용: python3 tests/update_test.py <banana-air 실행 파일>
"""
import concurrent.futures
import hashlib
import http.server
import io
import json
import os
import random
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
import zipfile

BIN, HERE = os.path.abspath(sys.argv[1]), os.path.dirname(os.path.abspath(__file__))
STORE = os.path.join(HERE, "..", "packaging", "store")
NEW = "9.0.0"
APP = "store/apps/bananaair"
SLOW = 1    # a failed case is repeated alone with waits this many times longer, to tell a busy disk from a real problem


def tree(version, wrapper=None):
    """앱 폴더에 들어갈 파일. 설치 ZIP처럼 한글 이름도 있다"""
    f = {f"{APP}/{n}.sh": open(os.path.join(STORE, n + ".sh"), "rb").read() for n in ("launch", "run", "put")}
    f[f"{APP}/VERSION"] = (version + "\n").encode()
    f[f"{APP}/사용안내.md"] = ("안내 " + version).encode()
    f[f"{APP}/bin/banana-air"] = wrapper or b"#!/bin/bash\necho new program $BANANA_AIR_APP\n"
    f["store/tiles/Banana Air.sh"] = open(os.path.join(STORE, "Banana Air.sh"), "rb").read() + version.encode()
    f["store/tiles/media/box/Banana Air.png"] = b"png" + version.encode()
    for i in range(12):
        f[f"{APP}/share/images/{i}.img"] = random.Random(version + str(i)).randbytes(60000)
    f[f"{APP}/lib/lib{'old' if version != NEW else 'new'}.so"] = b"lib"
    return f


def pack(files):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_DEFLATED) as z:
        for n, d in files.items():
            z.writestr(n, d)
    return b.getvalue()


ZIP = pack(tree(NEW))
SUM = hashlib.sha256(ZIP).hexdigest()


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, mode):
        super().__init__(("127.0.0.1", 0), Handler)
        self.mode, self.seen, self.base = mode, [], f"http://127.0.0.1:{self.server_address[1]}/u"
        threading.Thread(target=self.serve_forever, daemon=True).start()

    def handle_error(self, request, client_address):
        pass    # 받다가 그만두면 쓰던 연결이 끊긴다


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def reply(self, code, body=b"", **head):
        self.send_response(code)
        for k, v in head.items():
            self.send_header(k.replace("_", "-"), v)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        s, mode = self.server, self.server.mode
        s.seen.append((self.path, self.headers.get("Range"), self.headers.get("User-Agent")))
        name = f"Banana-Air-v{NEW}-rgds.zip"
        if self.path == "/u/latest":
            if mode in ("busy", "none"):
                return self.reply(403 if mode == "busy" else 404, b"{}")
            sums = "0" * 64 if mode == "damaged" else SUM
            size = 199 << 20 if mode == "space" else len(ZIP)
            return self.reply(200, json.dumps({"tag_name": "v" + ("0.0.1" if mode == "old" else NEW), "draft": False, "prerelease": False, "body": "새 버전 \"x\"", "assets": [
                {"name": name if mode != "old" else "Banana-Air-v0.0.1-rgds.zip", "size": size, "digest": "sha256:" + sums, "browser_download_url": s.base + "/get/" + name}]}).encode(), Content_Type="application/json")
        if self.path.startswith("/u/get/"):     # 깃허브처럼 다른 주소로 보낸다
            return self.reply(302, Location=s.base + "/file")
        m = re.match(r"bytes=(\d+)-", self.headers.get("Range") or "")
        at = int(m[1]) if m else 0
        part = ZIP[at:]
        self.send_response(206 if m else 200)
        self.send_header("Content-Length", str(len(part)))
        self.send_header("Accept-Ranges", "bytes")
        if m:
            self.send_header("Content-Range", f"bytes {at}-{len(ZIP) - 1}/{len(ZIP)}")
        self.end_headers()
        if mode == "cut" and at < len(ZIP) * 2 // 3:       # 세 번에 나눠 끊는다
            self.wfile.write(part[:len(ZIP) // 3 + 7])
            self.wfile.flush()
            self.connection.shutdown(2)
            return
        if mode == "slow":
            for i in range(0, len(part), 20000):
                self.wfile.write(part[i:i + 20000])
                time.sleep(0.2)
            return
        self.wfile.write(part)


class Card:
    """빈 카드에 지금 버전을 넣은 것. 앱은 메뉴의 항목으로 켠다"""

    def __init__(self, mode="ok"):
        self.dir = tempfile.mkdtemp(prefix="banana-air-update-")
        self.server = Server(mode)
        self.app = os.path.join(self.dir, APP)
        self.air = os.path.join(self.dir, "banana/air")
        self.write(tree("0.0.5", f'#!/bin/bash\nexport BANANA_AIR_ASSETS={shlexq(os.path.join(os.path.dirname(BIN), "..", "share"))}\nexec {shlexq(BIN)} --script "$SCRIPT"\n'.encode()))
        os.makedirs(self.air)
        shutil.copy(os.path.join(HERE, "lists", "tv.m3u"), self.air)

    def write(self, files):
        for n, d in files.items():
            p = os.path.join(self.dir, n)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, "wb") as f:
                f.write(d)

    def run(self, script, timeout=90, env={}):
        script, timeout = re.sub(r"wait:(\d+)", lambda m: f"wait:{int(m[1]) * SLOW}", script), timeout * SLOW
        e = dict(os.environ, HOME=self.dir, SCRIPT=script, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", BANANA_AIR_UPDATE=self.server.base, **env)
        r = subprocess.run(["bash", os.path.join(self.dir, "store/tiles/Banana Air.sh")], env=e, timeout=timeout, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        return r.returncode, self.log()

    def log(self, name="log.txt"):
        p = os.path.join(self.air, name)
        return open(p, encoding="utf-8", errors="replace").read() if os.path.exists(p) else ""

    def files(self):
        out = {}
        for d, _, fs in os.walk(os.path.join(self.dir, "store")):
            for f in fs:
                p = os.path.join(d, f)
                out[os.path.relpath(p, self.dir)] = open(p, "rb").read()
        return out

    def waiting(self):
        return os.path.exists(os.path.join(self.app, ".update"))

    def close(self):
        self.server.shutdown()
        self.server.server_close()
        shutil.rmtree(self.dir)


def shlexq(s):
    return "'" + s.replace("'", "'\\''") + "'"


# 설정의 마지막 줄 → 업데이트와 크레딧
OPEN = "wait:300,Start,Down,Down,Down,Down,A,Up,Down,Down,Down,Down,Down,Down,A,"


def ready(card, script="A,wait:2500,A,wait:9000,state"):
    return card.run(OPEN + script)


def update(mode):
    """확인 → 받기 → 다시 시작까지 한 번에. 끊기면 이어 받는다"""
    c = Card(mode)
    try:
        before = open(os.path.join(c.air, "tv.m3u"), "rb").read()
        code, log = ready(c, "A,wait:2500,A,wait:9000,state,A,wait:3000")
        old = c.log("log-old.txt")
        assert "upd=6" in old and "exit: 75" in old, old or log
        assert code == 0 and f"update: {NEW} installed over 0.0.5" in log and "new program " + c.app in log, log
        assert c.files() == tree(NEW), sorted(set(c.files()) ^ set(tree(NEW)))
        assert open(os.path.join(c.air, "tv.m3u"), "rb").read() == before
        got = [r for p, r, _ in c.server.seen if p == "/u/file"]
        assert len(got) == (3 if mode == "cut" else 1), got
        assert all(re.match(r"BananaAir/[\d.]+$", a) for _, _, a in c.server.seen), c.server.seen
        assert "http" not in old + log, "기록에 주소가 있음"
    finally:
        c.close()


def refused(mode, note):
    """받지 못하면 아무것도 바뀌지 않고, 다음에 켜도 그대로다"""
    c = Card(mode)
    try:
        before = c.files()
        code, log = ready(c, "A,wait:2500,state,A,wait:4000,state")
        assert code == 0 and "update: " + note in log, log
        assert "upd=6" not in log and c.files() == before and not c.waiting(), log
        if mode in ("busy", "none", "old", "space"):
            assert not any(p == "/u/file" for p, _, _ in c.server.seen), c.server.seen
    finally:
        c.close()


def stopped():
    """그만두기, 받다가 앱 끄기, 켤 때 저절로 확인하기"""
    c = Card("slow")
    try:
        before = c.files()
        code, log = ready(c, "A,wait:2500,A,wait:1500,state,A,wait:1500,state")
        assert re.findall(r"upd=(\d)", log) == ["5", "4"] and not c.waiting(), log
        code, log = ready(c, "A,wait:2500,A,wait:1500,state")
        assert c.waiting()
        code, log = c.run("wait:8500,state")
        assert "upd=4" in log and f"{NEW} is out" in log and not c.waiting() and c.files() == before, log
    finally:
        c.close()


def later():
    """받은 뒤 그냥 끄면 다음에 켤 때 바뀐다. 그 사이에 손으로 넣은 버전은 그대로 둔다"""
    c = Card()
    try:
        ready(c)
        assert c.waiting()
        code, log = c.run("wait:300")
        assert f"{NEW} installed" in log and c.files() == tree(NEW), log
    finally:
        c.close()
    c = Card()
    try:
        ready(c)
        with open(os.path.join(c.app, "VERSION"), "w") as f:
            f.write("0.0.7\n")
        code, log = c.run("wait:300,state")
        assert "0.0.7 was installed by hand" in log and "upd=1" in log and not c.waiting(), log
        assert open(os.path.join(c.app, "VERSION")).read() == "0.0.7\n"
    finally:
        c.close()


def full_card():
    """넣을 자리가 없으면 옛 버전이 그대로 켜진다. 이미 시작한 것은 이어서 한다"""
    c = Card()
    try:
        ready(c)
        fake = os.path.join(c.dir, "fake")
        os.makedirs(fake)
        with open(os.path.join(fake, "df"), "w") as f:
            f.write("#!/bin/bash\necho x; echo 'x 1 1 900 1% /'\n")
        os.chmod(os.path.join(fake, "df"), 0o755)
        path = {"PATH": fake + ":" + os.environ["PATH"]}
        saved = c.dir + "-saved"
        shutil.copytree(c.app, saved)
        code, log = c.run("wait:300,state", env=path)
        assert "not enough space" in log and "upd=1" in log and not c.waiting(), log
        assert open(os.path.join(c.app, "VERSION")).read() == "0.0.5\n"
        shutil.rmtree(c.app)
        shutil.move(saved, c.app)
        open(os.path.join(c.app, ".update/begun"), "w").close()
        code, log = c.run("wait:300", env=path)
        assert f"{NEW} installed" in log and c.files() == tree(NEW), log
    finally:
        c.close()


def power_cuts():
    """넣는 동안 아무 때나 전원이 꺼져도 다음 실행이 끝낸다. launch.sh는 늘 온전해야 한다"""
    c = Card()
    try:
        ready(c)
        saved = c.dir + "-saved"
        shutil.copytree(os.path.join(c.dir, "store"), saved)
        launches = {tree(v)[f"{APP}/launch.sh"] for v in ("0.0.5", NEW)}
        put = os.path.join(c.app, ".update", APP, "put.sh")
        rnd, cut, done = random.Random(7), 0, 0
        whole = 9
        for i in range(3):      # the shortest of three, or most cuts would come after the end on a busy disk
            shutil.rmtree(os.path.join(c.dir, "store"))
            shutil.copytree(saved, os.path.join(c.dir, "store"))
            start = time.time()
            subprocess.run(["bash", put, c.app], check=True, stdout=subprocess.DEVNULL)
            whole = min(whole, time.time() - start)
        for i in range(40):
            shutil.rmtree(os.path.join(c.dir, "store"))
            shutil.copytree(saved, os.path.join(c.dir, "store"))
            for k in range(rnd.randint(1, 3)):
                if not os.path.exists(os.path.join(c.app, ".update/ready")):
                    break
                p = subprocess.Popen(["bash", put, c.app], stdout=subprocess.DEVNULL, start_new_session=True)
                time.sleep(rnd.uniform(0, whole))
                try:
                    os.killpg(p.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                p.wait()
                assert open(os.path.join(c.app, "launch.sh"), "rb").read() in launches
                cut += os.path.exists(os.path.join(c.app, ".update/begun"))
            e = dict(os.environ, HOME=c.dir)
            subprocess.run(["bash", os.path.join(c.app, "launch.sh")], env=e, stdout=subprocess.DEVNULL)
            got = {k: v for k, v in c.files().items() if not k.endswith(".new")}
            assert got == tree(NEW), (i, sorted(k for k in set(got) | set(tree(NEW)) if got.get(k) != tree(NEW).get(k)))
            done += 1
        shutil.rmtree(saved)
        assert cut >= 15, f"도중에 끊은 것이 {cut}번뿐"
    finally:
        c.close()


CASES = {
    "받아서 다시 시작": lambda: update("ok"),
    "끊기면 이어 받기": lambda: update("cut"),
    "깨진 파일": lambda: refused("damaged", "damaged"),
    "바쁜 깃허브": lambda: refused("busy", "network denied"),
    "릴리스 없음": lambda: refused("none", "no release"),
    "옛 버전뿐": lambda: refused("old", "0.0.1 is the newest"),
    "그만두기": stopped,
    "나중에 켜기": later,
    "꽉 찬 카드": full_card,
    "도중에 꺼진 전원": power_cuts,
}


def attempt(name):
    t = time.time()
    try:
        CASES[name]()
        return name, None, time.time() - t
    except Exception as e:
        return name, f"{type(e).__name__}: {str(e)[-1500:]}", time.time() - t


if __name__ == "__main__":
    names = sys.argv[2:] or list(CASES)
    bad, again = 0, []
    with concurrent.futures.ThreadPoolExecutor(5) as pool:
        for name, err, took in pool.map(attempt, names):
            print(("느리게 다시 " if err else "통과 ") + f"{name} ({took:.1f}초)" + (f"\n{err}" if err else ""), flush=True)
            again += [name] if err else []
    SLOW = 4
    for name, err, took in map(attempt, again):
        print(("실패 " if err else "통과 ") + f"{name}, 느리게 ({took:.1f}초)" + (f"\n{err}" if err else ""), flush=True)
        bad += err is not None
    print(f"{len(names)}개 중 {bad}개 실패")
    sys.exit(bad > 0)
