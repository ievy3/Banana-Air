"""The real program against a stand-in for BananaOS's bluetooth script. No radio is touched.

Usage: python3 tests/bluetooth_test.py <banana-air>
"""
import concurrent.futures
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

BIN = sys.argv[1]
A, B, PAD, BAD, LE = (f"AA:BB:CC:DD:EE:0{i}" for i in (1, 2, 3, 4, 5))
FAKE = r'''#!/bin/bash
R=$BANANA_AIR_SYS D=$R/fake; echo "$*" >> $D/log
has() { grep -qx "$2" $D/$1; }
play() { [ -d "$R/run/banana/bt" ] || return; echo "$1 /org/bluealsa/x" > $R/run/banana/bt/audio; ( sleep .4; echo "device \"$1\"" > $R/run/banana/asound.conf ) >/dev/null 2>&1 & }
drop() { grep -vx "$1" $D/connected > $D/c; mv $D/c $D/connected; grep -q "$1" $R/run/banana/bt/audio 2>/dev/null && rm $R/run/banana/bt/audio; o=$(grep -xFf $D/paired $D/connected | tail -1); [ -n "$o" ] && play $o; }
list() { while IFS='|' read -r m k n; do p=0 c=0; has paired $m && p=1; has connected $m && c=1; printf '%s\t%s\t%s\t%s\t%s\n' $m $p $c $k "$n"; done < $D/around; }
case $1 in
up) [ -f $D/broken ] && exit 1
    [ -f $D/daemon ] || { sleep 1; sleep 300 </dev/null >/dev/null 2>&1 & p=$!; echo $p > $D/daemon; ls -l /proc/$p/fd | wc -l > $D/fds; env > $D/env; } ;;
devices) list ;;
scan) sleep 2; list ;;
pair) [ -f $D/slow ] && { timeout 30 sleep 30; echo late >> $D/log; }; sleep 1; [ $2 = AA:BB:CC:DD:EE:04 ] && { echo "ERROR Failed to pair: AuthenticationFailed"; exit 1; }; echo $2 >> $D/paired; echo $2 >> $D/connected; play $2; echo OK ;;
connect) sleep .5; echo $2 >> $D/connected; has connected $2 && [ ! -f $R/run/banana/bt/audio ] && play $2; echo OK ;;
disconnect) drop $2; echo OK ;;
esac
'''
CLI = r'''#!/bin/bash
D=$BANANA_AIR_SYS/fake; echo "cli $1 $3" >> $D/log
[ -f $D/level ] || echo 63 > $D/level
case $1 in
info) printf 'Device: x\nRunning: true\nDelay: 182.5 ms\nSoftVolume: %s\nVolume: L: %s R: %s\n' $([ -f $D/hard ] && echo false || echo true) $(cat $D/level) $(cat $D/level) ;;
volume) [ -f $D/reject_volume ] && exit 1; echo $3 > $D/level ;;
soft-volume) touch $D/hard ;;
esac
'''
DBUS = "#!/bin/sh\n" + "".join(f"echo 'string \"Address\"'\necho '  variant  string \"{m}\"'\necho 'string \"AddressType\"'\necho '  variant  string \"{t}\"'\n" for m, t in ((A, "public"), (LE, "random")))
DBUS += "".join(f"echo 'object path \"/org/bluez/hci0/dev_{m.replace(':', '_')}/sep1/fd0\"'\necho 'string \"Volume\"'\necho 'variant uint16 31'\n" for m in (A, B))
CONF = "# a comment\naccent = blue\nbluetooth = {}\nbt_audio = latency\n"


def case(name, script, on, paired=(), broken=False, slow=False, radio=False, reject_volume=False):
    r = tempfile.mkdtemp(prefix="banana-air-bt-")
    for d in ("fake", "data/banana", "run/banana/bt", "usr/libexec/banana", "usr/bin", "home"):
        os.makedirs(os.path.join(r, d))
    put = lambda p, s: open(os.path.join(r, p), "w").write(s)
    put("usr/libexec/banana/bluetooth", FAKE), put("usr/bin/bluealsa-cli", CLI), put("usr/bin/dbus-send", DBUS)
    for p in ("usr/libexec/banana/bluetooth", "usr/bin/bluealsa-cli", "usr/bin/dbus-send"):
        os.chmod(os.path.join(r, p), 0o755)
    put("data/banana/settings.conf", CONF.format("on" if on else "off"))
    put("fake/around", f"{A}|audio|XM4\n{B}|audio|Speaker\n{PAD}|gamepad|Xpad\n{BAD}|other|Zbad\n{LE}|other|A LE\n")
    put("fake/paired", "".join(p + "\n" for p in paired)), put("fake/connected", LE + "\n"), put("fake/log", "")
    if radio:
        put("home/radio.m3u", "#EXTM3U\n#EXTINF:-1,One\nhttp://127.0.0.1:9/x\n")
    if slow:
        put("fake/slow", "")
    if broken:
        put("fake/broken", "")
    if reject_volume:
        put("fake/reject_volume", "")
    p = subprocess.Popen([BIN, "--dir", os.path.join(r, "home"), "--size", "640x480", "--script", script], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, start_new_session=True,
                         env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", BANANA_AIR_SYS=r, LD_LIBRARY_PATH="/nowhere", BANANA_AIR_SENDER="/nonexistent"))
    t = time.time()
    out = p.communicate(timeout=60)[0].decode()
    try:
        os.killpg(p.pid, signal.SIGKILL)       # as run-store-app does at the end
    except ProcessLookupError:
        pass
    read = lambda f: open(os.path.join(r, f)).read() if os.path.exists(os.path.join(r, f)) else ""
    st = [dict(re.findall(r'(\w+)=("[^"]*"|\S*)', l)) for l in out.splitlines() if l.startswith("state ")]
    res = dict(out=out, st=st, log=read("fake/log").split("\n"), conf=read("data/banana/settings.conf"), daemon=read("fake/daemon").strip(), fds=read("fake/fds").strip(), env=read("fake/env"), rc=p.returncode, took=time.time() - t)
    print("ran", name, f"{res['took']:.1f}s", [(x["out"], x["blue"], x["modal"]) for x in st])
    shutil.rmtree(r, ignore_errors=True)
    return res


def alive(pid):
    try:
        return open(f"/proc/{pid}/stat").read().split()[2] != "Z"
    except OSError:
        return False


# Without a sender, Bluetooth immediately follows the built-in speaker.
OUTPUT = "Start,Down,Down,Down,Down,A,Down,Down,A,Down,Down,A,"
OPEN = "wait:600," + OUTPUT + "Down,A,"


def part0():
    r = case("turn on, pair, back to this device", OPEN + "Right,A,wait:7000,state,A,wait:4500,state," + OUTPUT + "Up,A,wait:1500,state", on=False)
    assert "bluetooth = on\nbt_audio" in r["conf"] and "# a comment\naccent = blue\n" in r["conf"], r["conf"]
    assert r["log"].index("up") < r["log"].index("scan"), r["log"]
    assert [x["blue"] for x in r["st"]][:1] == ["4"], r["out"]          # nothing is paired yet, so the pad can't be told apart
    assert len(r["st"]) == 3 and r["st"][2]["out"] == '"This device"' and r["st"][1]["modal"] == "0", r["out"]
    assert any(l.startswith("pair ") for l in r["log"]) and any(l.startswith("disconnect ") for l in r["log"]), r["log"]
    assert alive(r["daemon"]), "Bluetooth's services ended with the app"
    os.kill(int(r["daemon"]), signal.SIGKILL)
    assert int(r["fds"]) <= 5, "open files leaked: " + r["fds"]
    assert "LD_" not in r["env"] and "SDL_" not in r["env"], r["env"]


def part1():
    r = case("connect one, then another", OPEN + "wait:3500,Down,Up,A,wait:3000,state," + OUTPUT + "A,wait:3500,Down,A,wait:300,state,Right,A,wait:4500,state", on=True, paired=(A, B))
    assert r["st"][1]["modal"] == "23" and r["st"][1]["out"] == r["st"][0]["out"], r["out"]       # asked before the first is dropped
    assert {r["st"][0]["out"], r["st"][2]["out"]} == {'"XM4"', '"Speaker"'}, r["out"]
    assert sum(l.startswith("disconnect ") for l in r["log"]) == 1, r["log"]
    if r["daemon"]:
        os.kill(int(r["daemon"]), signal.SIGKILL)


def part2():
    r = case("pairing refused", OPEN + "wait:3500,Down,Down,A,wait:3000,state", on=True, paired=(PAD,))
    assert "can't pair" in r["out"] and r["st"][0]["modal"] == "21" and r["st"][0]["out"] == '"This device"', r["out"]
    assert "disconnect " + BAD in r["log"], r["log"]       # no link without sound is left behind
    os.kill(int(r["daemon"]), signal.SIGKILL)


def part3():
    r = case("doesn't turn on", OPEN + "Right,A,wait:1500,state", on=False, broken=True)
    assert "didn't turn on" in r["out"] and r["st"][0]["modal"] == "19" and "bluetooth = off" in r["conf"], r["out"] + r["conf"]


def part4():
    r = case("quit while pairing", OPEN + "wait:3500,A,wait:300", on=True)
    assert r["took"] < 9 and any(l.startswith("pair ") for l in r["log"]), (r["took"], r["log"])
    os.kill(int(r["daemon"]), signal.SIGKILL)


def part5():
    r = case("cancel while pairing", OPEN + "wait:3500,A,wait:1500,state,A,wait:2500,state,A,wait:300,A,wait:1500,state", on=True, slow=True)
    assert r["out"].count("bluetooth: canceled") == 2 and "can't pair" not in r["out"], r["out"]
    pairs = [l for l in r["log"] if l.startswith("pair ")]
    assert len(pairs) in (1, 2) and "late" not in r["log"] and r["log"].count(pairs[0].replace("pair", "disconnect")) == len(pairs), r["log"]
    left = [p for p in os.listdir("/proc") if p.isdigit() and alive(p) and b"sleep\x0030\x00" in open(f"/proc/{p}/cmdline", "rb").read()]
    assert not left, "the attempt still runs"
    os.kill(int(r["daemon"]), signal.SIGKILL)


def part6():
    r = case("the device's own volume", "wait:600,A,wait:300," + OUTPUT + "Down,A,wait:3500,A,wait:5000,state,Right,Right,wait:2600,state", on=True, paired=(A, B), radio=True)
    assert "the device's own" in r["out"], r["out"]
    v = [l for l in r["log"] if l.startswith("cli volume") or l.startswith("cli soft-volume")]
    assert v[:2] == ["cli volume 31", "cli soft-volume off"], v       # from where the device is, then its own
    assert [x["vol"] for x in r["st"]] == ["24", "34"] and v[-1] == "cli volume 43", (r["st"], v)
    os.kill(int(r["daemon"]), signal.SIGKILL)


def part7():
    r = case("initial volume refused", OPEN + "wait:3500,A,wait:5000,state", on=True, paired=(A, B), reject_volume=True)
    os.kill(int(r["daemon"]), signal.SIGKILL)
    assert "cli volume 31" in r["log"] and "cli soft-volume off" not in r["log"], r["log"]
    assert "the device's own" not in r["out"] and r["st"][0]["vol"] == "60", r["out"]


with concurrent.futures.ThreadPoolExecutor() as pool:
    for x in [pool.submit(p) for p in (part0, part1, part2, part3, part4, part5, part6, part7)]:
        x.result()
print("bluetooth_test: all passed")
