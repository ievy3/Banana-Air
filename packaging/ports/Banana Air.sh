#!/bin/bash
# Banana Air 실행: BananaOS의 Ports에서 시작한다.
# 받는 환경: run-port가 HOME, SDL_KMSDRM_FIRST 등을 정하고, 아래 패널의 백라이트를 끈 채로 이 파일을 부른다.
D=$(cd "$(dirname "$0")" && pwd)/BananaAir
DATA=/data/banana
[ -d "$DATA" ] || DATA=$HOME/banana
export BANANA_AIR_HOME=$DATA/air
mkdir -p "$BANANA_AIR_HOME"
LOG=$BANANA_AIR_HOME/log.txt
[ -f "$LOG" ] && mv -f "$LOG" "$BANANA_AIR_HOME/log-old.txt"
exec > "$LOG" 2>&1
echo "Banana Air $(cat "$D/VERSION") / $(sed -n 's/^PRETTY_NAME=//p' /etc/os-release 2>/dev/null) / $(cat /proc/device-tree/model 2>/dev/null | tr -d '\0')"

# 두 패널을 모두 쓴다. Ports는 한 패널용이라 다른 쪽을 꺼 두므로, 그 표시를 지우고 다시 켠다
OFF=/run/banana/panel-off
if [ -f "$OFF" ]; then
	BL=$(head -n 1 "$OFF")
	rm -f "$OFF"
	case $BL in /sys/class/backlight/*) echo 0 > "$BL/bl_power" ;; esac
fi
light() { for b in /sys/class/backlight/*/bl_power; do [ -w "$b" ] && echo 0 > "$b"; done; }

# 카드가 실행 권한을 저장하지 않는 파일 시스템이면 메모리로 옮겨 실행한다
BIN=$D/bin/banana-air
RUN=
if ! chmod +x "$BIN" 2>/dev/null || [ ! -x "$BIN" ]; then
	RUN=$(mktemp -d /tmp/banana-air-XXXXXX) && cp "$BIN" "$RUN/banana-air" && chmod +x "$RUN/banana-air" && BIN=$RUN/banana-air
fi
export BANANA_AIR_ASSETS=$D/share
export LD_LIBRARY_PATH=$D/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}

"$BIN" &
APP=$!
trap 'kill -TERM $APP 2>/dev/null' TERM INT HUP
wait $APP; S=$?
while kill -0 $APP 2>/dev/null; do wait $APP; S=$?; done
light
[ -n "$RUN" ] && rm -rf "$RUN"
echo "exit: $S"
exit $S
