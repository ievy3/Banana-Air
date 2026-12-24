#!/bin/bash
# Banana Air 실행: 앱 메뉴의 항목(store/tiles/Banana Air.sh)이 부른다.
# 받는 환경: run-store-app이 HOME, SDL_KMSDRM_FIRST 등을 정하고, 두 패널을 모두 켠 채로 부른다.
D=$(cd "$(dirname "$0")" && pwd)
DATA=/data/banana
[ -d "$DATA" ] || DATA=$HOME/banana
export BANANA_AIR_HOME=$DATA/air
mkdir -p "$BANANA_AIR_HOME"
LOG=$BANANA_AIR_HOME/log.txt
[ -f "$LOG" ] && mv -f "$LOG" "$BANANA_AIR_HOME/log-old.txt"
exec > "$LOG" 2>&1
echo "Banana Air $(cat "$D/VERSION") / $(sed -n 's/^PRETTY_NAME=//p' /etc/os-release 2>/dev/null) / $(cat /proc/device-tree/model 2>/dev/null | tr -d '\0')"

# 화면 끄기를 쓰다 앱이 비정상으로 끝나도 메뉴가 보이게, 끝나면 백라이트를 켠다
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
