"""시험용 영상과 소리를 만든다. 모두 ffmpeg의 시험 신호라 저작권 문제가 없다.

사용: python tests/make_media.py <ffmpeg 경로> <출력 폴더>
채널마다 소리 높이가 달라서 녹음만으로 어느 방송이 나왔는지 알 수 있다.
"""
import os
import subprocess
import sys

ff, out = sys.argv[1], sys.argv[2]
SEC = 30
GOP = ["-g", "60", "-keyint_min", "60", "-sc_threshold", "0", "-force_key_frames", "expr:gte(t,n_forced*2)"]
X264 = ["-c:v", "libx264", "-preset", "veryfast", "-pix_fmt", "yuv420p", *GOP]


def hls(name, size, tone, extra=(), codec=X264, video="testsrc2"):
    d = os.path.join(out, name)
    os.makedirs(d, exist_ok=True)
    return ["-f", "lavfi", "-i", f"{video}=size={size}:rate=30", "-f", "lavfi", "-i", f"sine=frequency={tone}:sample_rate=48000",
            "-t", str(SEC), *codec, "-c:a", "aac", "-b:a", "96k", "-ac", "2", *extra,
            "-f", "segment", "-segment_time", "2", "-segment_format", "mpegts", os.path.join(d, "%03d.ts")]


# 2초마다 0.2초 동안 흰 화면과 1kHz 소리가 함께 나온다
SYNC = ["-f", "lavfi", "-i", "color=black:size=640x360:rate=30,drawbox=c=white:t=fill:enable='lt(mod(t,2),0.2)'",
        "-f", "lavfi", "-i", "aevalsrc='if(lt(mod(t,2),0.2),0.5*sin(2*PI*1000*t),0)':s=48000", "-t", str(SEC), *X264,
        "-c:a", "aac", "-b:a", "128k", "-ac", "2", "-f", "segment", "-segment_time", "2", "-segment_format", "mpegts"]

jobs = {
    "tv360": hls("tv360", "640x360", 440),
    "tv720": hls("tv720", "1280x720", 440),
    "tv480": hls("tv480", "640x480", 550),
    "hevc": hls("hevc", "640x360", 440, codec=["-c:v", "libx265", "-preset", "ultrafast", "-pix_fmt", "yuv420p", "-x265-params", "log-level=error", *GOP]),
    "radio.mp3": ["-f", "lavfi", "-i", "sine=frequency=880:sample_rate=44100", "-t", str(SEC), "-ac", "2", "-c:a", "libmp3lame", "-b:a", "128k", "-write_xing", "0", "-id3v2_version", "0", os.path.join(out, "radio.mp3")],
    "radio.aac": ["-f", "lavfi", "-i", "sine=frequency=1320:sample_rate=48000", "-t", str(SEC), "-ac", "2", "-c:a", "aac", "-b:a", "96k", "-f", "adts", os.path.join(out, "radio.aac")],
    "tv.ts": ["-f", "lavfi", "-i", "testsrc2=size=640x360:rate=30", "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=48000", "-t", str(SEC), *X264, "-c:a", "aac", "-b:a", "96k", "-ac", "2", "-f", "mpegts", os.path.join(out, "tv.ts")],
}
os.makedirs(os.path.join(out, "sync"), exist_ok=True)
jobs["sync"] = [*SYNC, os.path.join(out, "sync", "%03d.ts")]
os.makedirs(os.path.join(out, "aac"), exist_ok=True)
jobs["aac"] = ["-f", "lavfi", "-i", "sine=frequency=660:sample_rate=48000", "-t", str(SEC), "-ac", "2", "-c:a", "aac", "-b:a", "96k",
               "-f", "segment", "-segment_time", "2", "-segment_format", "mpegts", os.path.join(out, "aac", "%03d.ts")]

# fMP4 조각으로 된 HLS. 영상의 머리가 init.mp4에 따로 있다
os.makedirs(os.path.join(out, "fmp4"), exist_ok=True)
jobs["fmp4"] = ["-f", "lavfi", "-i", "testsrc2=size=640x360:rate=30", "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=48000", "-t", str(SEC), *X264, "-c:a", "aac", "-b:a", "96k", "-ac", "2",
                "-f", "hls", "-hls_time", "2", "-hls_playlist_type", "vod", "-hls_segment_type", "fmp4", "-hls_fmp4_init_filename", "init.mp4", "-hls_segment_filename", out + "/fmp4/%03d.m4s", out + "/fmp4/index.m3u8"]     # 역슬래시로 주면 윈도우의 ffmpeg가 init.mp4를 엉뚱한 폴더에 쓴다

os.makedirs(out, exist_ok=True)
procs = {n: subprocess.Popen([ff, "-hide_banner", "-loglevel", "error", "-y", "-threads", "2", *a]) for n, a in jobs.items()}
bad = [n for n, p in procs.items() if p.wait()]
print("실패:", bad) if bad else print("만듦:", ", ".join(procs))
sys.exit(bool(bad))
