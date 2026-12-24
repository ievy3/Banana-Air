"""시험용 방송 서버. 표준 라이브러리만 쓴다.

사용: python3 tests/stream_server.py <make_media.py 출력 폴더> <작업 폴더>
포트: 8390 HTTP · 8391 정상 인증서 · 8392 다른 이름 · 8393 모르는 발급자 · 8394 기한 지남
작업 폴더에 시험용 인증 기관(ca.pem)과 요청 기록(requests.log)을 남긴다.
"""
import gzip
import http.server
import os
import socketserver
import ssl
import subprocess
import sys
import threading
import time

MEDIA, WORK = sys.argv[1], sys.argv[2]
HTTP, GOOD, WRONG, SELF, EXPIRED = range(int(os.environ.get("BA_PORT", "8390")), int(os.environ.get("BA_PORT", "8390")) + 5)
SEGS = {d: sorted(os.listdir(os.path.join(MEDIA, d))) for d in os.listdir(MEDIA) if os.path.isdir(os.path.join(MEDIA, d))}
START = time.time() - 600
KEY = bytes(range(16))
log_lock = threading.Lock()
hits = {}


def log(text):
    with log_lock, open(os.path.join(WORK, "requests.log"), "a", encoding="utf-8") as f:
        f.write(f"{time.time():.3f} {text}\n")


def certs():
    def run(*a):
        subprocess.run(["openssl", *a], cwd=WORK, check=True, capture_output=True)
    for ca in ("ca", "other"):
        run("req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", ca + ".key", "-out", ca + ".pem", "-days", "30", "-subj", "/CN=Banana Test " + ca)
    for name, ca, host, days in (("good", "ca", "localhost", "30"), ("wrong", "ca", "wrong.example", "30"), ("self", "other", "localhost", "30"), ("expired", "ca", "localhost", "-1")):
        run("req", "-newkey", "rsa:2048", "-nodes", "-keyout", name + ".key", "-out", name + ".csr", "-subj", "/CN=" + host)
        with open(os.path.join(WORK, name + ".ext"), "w") as f:
            f.write("subjectAltName=DNS:" + host)
        extra = ["-days", days] if days != "-1" else ["-not_before", "20200101000000Z", "-not_after", "20200201000000Z"]
        if days == "-1" and b"not_before" not in subprocess.run(["openssl", "x509", "-help"], capture_output=True).stderr:
            # 예전 openssl: ca 명령으로 지난 날짜를 준다
            open(os.path.join(WORK, "index.txt"), "w").close()
            with open(os.path.join(WORK, "ca.cnf"), "w") as f:
                f.write(f"[ca]\ndefault_ca=d\n[d]\ndatabase=index.txt\nrand_serial=yes\nnew_certs_dir=.\ncertificate=ca.pem\nprivate_key=ca.key\ndefault_md=sha256\npolicy=p\n[p]\ncommonName=supplied\n")
            run("ca", "-batch", "-config", "ca.cnf", "-in", "expired.csr", "-out", "expired.pem", "-startdate", "20200101000000Z", "-enddate", "20200201000000Z", "-extfile", "expired.ext", "-notext")
            continue
        run("x509", "-req", "-in", name + ".csr", "-CA", ca + ".pem", "-CAkey", ca + ".key", "-CAcreateserial", "-out", name + ".pem", "-extfile", name + ".ext", *extra)


def live(name, prefix="", key=""):
    """벽시계로 흘러가는 실시간 목록. 처음으로 돌아갈 때 시각이 튀므로 DISCONTINUITY를 넣는다"""
    segs = SEGS[name]
    n = int((time.time() - START) / 2)
    out = ["#EXTM3U", "#EXT-X-VERSION:3", "#EXT-X-TARGETDURATION:2", f"#EXT-X-MEDIA-SEQUENCE:{n}", f"#EXT-X-DISCONTINUITY-SEQUENCE:{(n - 1) // len(segs)}"]
    if key:
        out.append(f'#EXT-X-KEY:METHOD=AES-128,URI="{key}",IV=0x00000000000000000000000000000000')
    for i in range(n, n + 6):
        if i % len(segs) == 0:
            out.append("#EXT-X-DISCONTINUITY")
        out += ["#EXTINF:2.0,", f"{prefix}{segs[i % len(segs)]}"]
    return "\n".join(out) + "\n"


def channels(name, n=2):
    """채널 목록. 앞의 둘은 정해진 Referer와 User-Agent를 보내야 열린다"""
    at = f"http://localhost:{HTTP}/c/{name}/need/"
    out = ["#EXTM3U", '#EXTINF:-1 tvg-id="One.kr@SD" http-referrer="https://ref.invalid/" http-user-agent="Banana Test, 1.0" group-title="News;Music",하나 (720p)', at + "tv360/live.m3u8",
           '#EXTINF:-1 tvg-id="Two.jp@SD" group-title="Undefined",둘', "#EXTVLCOPT:http-referrer=https://ref.invalid/", "#EXTVLCOPT:http-user-agent=Banana Test, 1.0", at + "tv.ts"]
    for i in range(2, n):
        out += [f'#EXTINF:-1 tvg-id="Ch{i}.{("us", "in", "kr", "fr")[i % 4]}@SD" tvg-logo="https://logo.invalid/{i}.png" group-title="G{i % 30}",채널 {i} (1080p) [Not 24/7]', f"https://cdn{i % 90}.example.invalid/live/channel{i}/playlist.m3u8"]
    return "\n".join(out) + "\n"


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def body(self, data, ctype, code=200, **head):
        if isinstance(data, str):
            data = data.encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        for k, v in head.items():
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(data)

    def go(self, url):
        self.body(b"", "text/plain", 302, Location=url)

    def stream(self, name, ctype, rate, icy=False, seconds=None, then="close", burst=2.0):
        """파일을 실제 속도로 되풀이해 보낸다. 처음 burst초는 한꺼번에 준다"""
        with open(os.path.join(MEDIA, name), "rb") as f:
            data = f.read()
        want = icy and self.headers.get("Icy-MetaData") == "1"
        self.send_response(200)
        self.send_header("Content-Type", ctype)
        self.send_header("Connection", "close")
        if want:
            self.send_header("icy-metaint", "8000")
            self.send_header("icy-name", "Banana FM")
        self.end_headers()
        self.close_connection = True
        t0, sent, pos, last = time.time(), 0, 0, None
        while seconds is None or sent < (seconds + burst) * rate:
            due = (time.time() - t0 + burst) * rate
            if sent > due:
                time.sleep(0.02)
                continue
            chunk = (data[pos:pos + 8000] if pos + 8000 <= len(data) else data[pos:] + data[:pos + 8000 - len(data)])
            pos = (pos + 8000) % len(data)
            self.wfile.write(chunk)
            sent += len(chunk)
            if want:
                title = "바나나 재즈 - 밤 산책" if time.time() - t0 < 4 else "It's 바나나 - 새벽"
                meta = b"" if title == last else f"StreamTitle='{title}';StreamUrl='';".encode()
                last = title
                meta += b"\0" * (-len(meta) % 16)
                self.wfile.write(bytes([len(meta) // 16]) + meta)
        if then == "hang":
            time.sleep(60)

    def do_GET(self):
        port = self.server.server_address[1]
        path = self.path.split("?")[0]
        with log_lock:
            hits[path] = hits.get(path, 0) + 1
            hit = hits[path]
        log(f"{port} GET {path}")
        try:
            self.route(port, path, hit)
        except (BrokenPipeError, ConnectionResetError, ssl.SSLError, TimeoutError):
            log(f"{port} GONE {path}")
            self.close_connection = True

    def route(self, port, path, hit):
        m3u, ts = "application/vnd.apple.mpegurl", "video/mp2t"
        parts = path.strip("/").split("/")
        name = parts[1] if parts[0] == "c" else ""
        # /<영상>/live.m3u8, /<영상>/000.ts. 앞에 /c/<아무 이름>을 붙이면 시험별로 기록이 나뉜다
        if parts[0] == "c":
            parts = parts[2:]
        base = parts[0]
        if base == "need":          # 정해진 머리글이 없으면 거부한다
            if (self.headers.get("Referer"), self.headers.get("User-Agent")) != ("https://ref.invalid/", "Banana Test, 1.0"):
                return self.body("no", "text/plain", 403)
            parts = parts[1:]
            base = parts[0]
        # 묻지 않아도 압축해서 보내는 서버. 재생목록만 압축하고, 길이를 알리는 것과 나누어 보내는 것과 그대로 보내는 것을 번갈아 한다
        if base == "gz" and parts[-1] == "live.m3u8":
            data = live(parts[1]).encode()
            if hit % 3 == 0:
                return self.body(data, m3u)
            data = gzip.compress(data)
            if hit % 3 == 1:
                return self.body(data, m3u, **{"Content-Encoding": "gzip"})
            self.send_response(200)
            self.send_header("Content-Encoding", "gzip")
            self.send_header("Transfer-Encoding", "chunked")
            self.end_headers()
            for i in range(0, len(data), 50):
                self.wfile.write(b"%x\r\n%s\r\n" % (len(data[i:i + 50]), data[i:i + 50]))
            return self.wfile.write(b"0\r\n\r\n")
        if base == "gz" and parts[1] == "fmp4" and parts[2] in SEGS["fmp4"]:       # 여기는 영상의 머리와 조각까지 모두 압축한다
            with open(os.path.join(MEDIA, *parts[1:]), "rb") as f:
                return self.body(gzip.compress(f.read(), 1), m3u if parts[2] == "index.m3u8" else "video/mp4", **{"Content-Encoding": "gzip"})
        if base == "gz":
            parts = parts[1:]
            base = parts[0]
        if base == "gz-broken.m3u8":
            data = bytearray(gzip.compress(live("tv360").encode()))
            data[12:40] = b"\xff" * 28
            return self.body(bytes(data), m3u, **{"Content-Encoding": "gzip"})
        if base in ("list-gz", "list-gz0") or base in ("list-gzcut", "list-gzbad") and hit > 1:    # 0은 압축한 것이 원래보다 길다. cut은 길이 없이 반만 보내고 닫기
            data = bytearray(gzip.compress(channels(name, 500).encode(), 0 if base == "list-gz0" else 9))
            if base == "list-gzbad":
                data[2000:2100] = b"\xff" * 100
            if base != "list-gzcut":
                return self.body(bytes(data), "audio/x-mpegurl", **{"Content-Encoding": "gzip"})
            self.send_response(200)
            self.send_header("Content-Encoding", "gzip")
            self.send_header("Connection", "close")
            self.end_headers()
            self.close_connection = True
            return self.wfile.write(data[:len(data) // 2])
        # 채널 목록. 재생기가 먼저 열어 목록인 것을 알고, 그다음 요청이 목록을 받는 것이다
        if base == "list.m3u" or base.startswith("list-") and hit == 1:
            return self.body(channels(name), "audio/x-mpegurl")
        if base == "big.m3u":
            return self.body(channels(name, 11500), "audio/x-mpegurl")
        if base == "list-cut":
            data = channels(name, 500).encode()
            self.send_response(200)
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data[:len(data) // 2])
            self.close_connection = True
            return
        if base in ("list-chunk", "list-part", "list-half", "list-open"):   # 나누어 보내기: 끝까지, 조각 사이에서 끊김, 조각 안에서 끊김. open은 길이 없이 보내고 닫기
            data = channels(name, 500).encode()
            self.send_response(200)
            self.send_header("Connection", "close")
            if base != "list-open":
                self.send_header("Transfer-Encoding", "chunked")
            self.end_headers()
            self.close_connection = True
            if base == "list-open":
                return self.wfile.write(data)
            for i in range(0, len(data) if base == "list-chunk" else len(data) // 2, 4000):
                piece = data[i:i + 4000]
                self.wfile.write(b"%x\r\n%s\r\n" % (len(piece), piece))
            self.wfile.write(b"0\r\n\r\n" if base == "list-chunk" else b"fa0\r\n#EXTINF:-1,Half" if base == "list-half" else b"")
            return
        if base == "list-huge":     # 길이를 알려 주지 않고 13MB
            self.send_response(200)
            self.send_header("Connection", "close")
            self.end_headers()
            self.close_connection = True
            for _ in range(13):
                self.wfile.write(b"# " + b"x" * ((1 << 20) - 3) + b"\n")
            return
        if base == "list-slow":
            data = channels(name, 5000).encode()
            self.send_response(200)
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            for i in range(0, len(data), 2000):
                self.wfile.write(data[i:i + 2000])
                time.sleep(0.1)
            return
        if base == "list-https":
            return self.go(f"https://localhost:{GOOD}/c/{name}/list.m3u")
        if base == "list-tls":
            return self.go(f"https://localhost:{SELF}/c/{name}/list.m3u")
        if base == "list-file":
            return self.go("file:///etc/passwd")
        if base == "list-403":
            return self.body("no", "text/plain", 403)
        if base in SEGS and len(parts) == 2:
            if parts[1] == "live.m3u8":
                return self.body(live(base), m3u)
            if parts[1] in SEGS[base]:
                with open(os.path.join(MEDIA, base, parts[1]), "rb") as f:
                    return self.body(f.read(), ts if base != "fmp4" else m3u if parts[1] == "index.m3u8" else "video/mp4")
        if base == "master.m3u8":
            return self.body("#EXTM3U\n" + "".join(f"#EXT-X-STREAM-INF:BANDWIDTH={b},RESOLUTION={r},CODECS=\"avc1.4d401f,mp4a.40.2\"\n{u}/live.m3u8\n"
                             for b, r, u in ((800000, "640x360", "tv360"), (5000000, "1920x1080", "tv1080"), (2500000, "1280x720", "tv720"))), m3u)
        if base == "aes.m3u8":
            return self.body(live("tv360", "enc/", "key.bin"), m3u)
        if base == "key.bin":
            return self.body(KEY, "application/octet-stream")
        if base == "enc":
            with open(os.path.join(MEDIA, "tv360", parts[1]), "rb") as f:
                r = subprocess.run(["openssl", "enc", "-aes-128-cbc", "-K", KEY.hex(), "-iv", "0" * 32], input=f.read(), capture_output=True)
            return self.body(r.stdout, ts)
        if base == "radio.mp3":
            return self.stream("radio.mp3", "audio/mpeg", 16000, icy=True)
        if base == "radio.aac":
            return self.stream("radio.aac", "audio/aac", os.path.getsize(os.path.join(MEDIA, "radio.aac")) / 30)
        if base == "tv.ts":
            return self.stream("tv.ts", ts, os.path.getsize(os.path.join(MEDIA, "tv.ts")) / 30)
        if base == "radio.pls":
            return self.body("[playlist]\nNumberOfEntries=1\nFile1=http://localhost:%d/radio.mp3\nTitle1=x\n" % HTTP, "audio/x-scpls")
        if base == "403":
            return self.body("no", "text/plain", 403)
        if base == "404":
            return self.body("no", "text/plain", 404)
        if base == "503":
            return self.body("no", "text/plain", 503)
        if base == "html":
            return self.body("<!DOCTYPE html><html><body>" + "hello " * 4000 + "</body></html>", "text/html")
        if base == "hang":
            time.sleep(60)
            return
        if base == "drop.mp3":      # 첫 연결만 4초 뒤에 끊긴다
            return self.stream("radio.mp3", "audio/mpeg", 16000, seconds=4 if hit == 1 else None, burst=1.0)
        if base == "stall.mp3":     # 첫 연결은 4초 뒤에 말없이 멈춘다
            return self.stream("radio.mp3", "audio/mpeg", 16000, seconds=4 if hit == 1 else None, burst=1.0, then="hang")
        if base == "short.mp3":     # 늘 2초 뒤에 끊긴다
            return self.stream("radio.mp3", "audio/mpeg", 16000, seconds=1, burst=1.0)
        if base == "to-https.mp3":
            return self.go(f"https://localhost:{GOOD}/radio.mp3")
        if base == "to-bad-https.mp3":
            return self.go(f"https://localhost:{SELF}/radio.mp3")
        if base == "to-file.mp3":
            return self.go("file:///etc/passwd")
        if base == "to-ftp.mp3":
            return self.go(f"ftp://localhost:{HTTP}/radio.mp3")
        if base == "to-hls.m3u8":
            return self.go("/c/moved/tv360/live.m3u8")
        if base == "nested-file.m3u8":
            return self.body("#EXTM3U\n#EXT-X-TARGETDURATION:2\n#EXT-X-MEDIA-SEQUENCE:1\n#EXTINF:2,\nfile:///etc/passwd\n#EXTINF:2,\nfile:///etc/hosts\n#EXTINF:2,\nfile:///etc/hosts\n", m3u)
        if base == "nested-bad-https.m3u8":
            return self.body(live("tv360", f"https://localhost:{SELF}/c/nested/tv360/"), m3u)
        if base == "nested-good-https.m3u8":
            return self.body(live("tv360", f"https://localhost:{GOOD}/c/nested/tv360/"), m3u)
        if base == "nested-403.m3u8":
            return self.body(live("tv360", "/403/"), m3u)
        self.body("?", "text/plain", 404)


class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    allow_reuse_address = True
    request_queue_size = 64
    ctx = None

    def finish_request(self, request, addr):
        if self.ctx:
            try:
                request.settimeout(10)
                request = self.ctx.wrap_socket(request, server_side=True)
                request.settimeout(None)
            except (ssl.SSLError, OSError) as e:
                log(f"{self.server_address[1]} TLS-REFUSED {type(e).__name__}")
                return
        super().finish_request(request, addr)

    def handle_error(self, request, addr):
        pass


os.makedirs(WORK, exist_ok=True)
certs()
for port, cert in ((HTTP, None), (GOOD, "good"), (WRONG, "wrong"), (SELF, "self"), (EXPIRED, "expired")):
    s = Server(("127.0.0.1", port), Handler)
    if cert:
        s.ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        s.ctx.load_cert_chain(os.path.join(WORK, cert + ".pem"), os.path.join(WORK, cert + ".key"))
    threading.Thread(target=s.serve_forever, daemon=True).start()
print("준비됨", flush=True)
try:
    while True:
        time.sleep(3600)
except KeyboardInterrupt:
    pass
