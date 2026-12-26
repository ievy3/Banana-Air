#!/bin/bash
# 설치 ZIP을 빈 카드 폴더에 풀고 실행 스크립트로 돌려 본다. 기기가 없으므로 ARM64 프로그램은 qemu로 실행한다.
#   tests/install_test.sh <설치 ZIP> <qemu-aarch64-static> <시스템 라이브러리 폴더(-L)> <SDL2와 FreeType이 있는 폴더> <시험 영상 폴더>
set -u
ZIP=$1 Q=$2 SYS=$3 EXTRA=$4 MEDIA=$5 HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d /tmp/banana-air-install-XXXXXX)
C=$W/card; bad=0
ok() { if eval "$2"; then echo "통과 $1"; else echo "실패 $1"; bad=1; fi; }
unpack() {
	python3 -I -c 'import sys,zipfile,os
z=zipfile.ZipFile(sys.argv[1])
for i in z.infolist():
    p=z.extract(i,sys.argv[2]); os.chmod(p,(i.external_attr>>16)&0o777)' "$ZIP" "$C"
	# 진짜 프로그램은 옆으로 옮기고 그 자리에 qemu로 부르는 파일을 놓는다. FFmpeg는 ZIP에 든 것을 쓴다
	mv "$C/store/apps/bananaair/bin/banana-air" "$W/real"
	printf '#!/bin/bash\nexec %q -L %q -E LD_LIBRARY_PATH="$LD_LIBRARY_PATH:%s" %q --script "$SCRIPT" --shots %q\n' "$Q" "$SYS" "$EXTRA" "$W/real" "$W" > "$C/store/apps/bananaair/bin/banana-air"
	chmod +x "$C/store/apps/bananaair/bin/banana-air"
}
run() { SCRIPT=$1 HOME=$C SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy bash "$C/store/tiles/Banana Air.sh"; }
mkdir -p "$C"
export BA_PORT=8690
python3 "$HERE/stream_server.py" "$MEDIA" "$W/server" > "$W/server.log" & SRV=$!
for i in $(seq 50); do grep -q 준비 "$W/server.log" && break; sleep 0.2; done
A=$C/banana/air

unpack
ok "앱 메뉴의 항목과 앱 폴더만 있고, 다른 앱과 함께 쓰는 목록 파일은 없음" '[ "$(cd "$C" && find . -type f -not -path "./store/apps/bananaair/*" | sort)" = "./store/tiles/Banana Air.sh
./store/tiles/media/box/Banana Air.png" ]'
ok "FFmpeg가 ZIP에 들어 있음" '[ "$(ls "$C/store/apps/bananaair/lib" | wc -l)" = 5 ] && ! ls "$EXTRA" | grep -q "libav"'
run "wait:500,state,B,Right,A,wait:5000"
ok "빈 카드: 폴더를 만들고 정상 종료" '[ -d "$A" ] && grep -q "^state idle" "$A/log.txt" && grep -q "^exit: 0" "$A/log.txt"'

printf '#EXTM3U\n#EXTINF:-1 tvg-id="fm" group-title="음악",바나나 FM\nhttp://localhost:8690/c/i/radio.mp3\n#EXTINF:-1 tvg-id="two",둘째\nhttp://localhost:8690/c/i/radio.aac\n' > "$A/radio.m3u"
cp "$A/radio.m3u" "$W/radio.before"
run "X,A,wait:10000,state,Select,wait:500"	# 바쁜 PC에서 qemu로 돌리면 첫 소리까지 5초를 넘기도 한다
ok "ZIP에 든 FFmpeg로 라디오 재생" 'grep -q "^state playing ch=radio:fm" "$A/log.txt"'
ok "즐겨찾기와 마지막 채널 저장" 'tr -d " \n" < "$A/state.json" | grep -q "\"favorites\":\[\"radio:fm\"\].*\"last\":\"radio:fm\""'

unpack	# 새 버전을 덮어쓴 셈이다
n=$(grep -c GET "$W/server/requests.log")
run "wait:2500,state"
cp "$A/log.txt" "$W/log.before"
ok "덮어쓴 뒤에도 즐겨찾기가 남고 자동으로 재생하지 않음" 'grep -q "^state stopped ch=radio:fm.* fav=1 " "$A/log.txt" && [ "$(grep -c GET "$W/server/requests.log")" = "$n" ]'
ok "사용자의 채널 파일을 바꾸지 않음" 'cmp -s "$A/radio.m3u" "$W/radio.before"'
run "wait:500,Start,Down,Down,Down,Down,A,A,A,state,wait:300"
run "wait:500,state"
ok "처음에는 영어, 설정에서 바꾼 언어(중국어)는 다시 켜도 유지" 'grep -q "lang=zh" "$A/log.txt" && grep -q "\"language\": \"zh\"" "$A/state.json" && grep -q "lang=en" "$W/log.before"'
ok "이전 기록을 남김" '[ -f "$A/log-old.txt" ]'

rm -f "$A/log.txt"	# 앞 실행의 기록을 보고 껐다고 여기지 않게
SCRIPT="Down,X,A,wait:60000" HOME=$C SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy bash "$C/store/tiles/Banana Air.sh" & L=$!
for i in $(seq 150); do grep -q " playing radio:two" "$A/log.txt" && break; sleep 0.2; done	# 켜지기 전에 끄면 시험이 되지 않는다
T0=$(date +%s%N); kill -TERM $L; wait $L; MS=$((($(date +%s%N) - T0) / 1000000))
ok "메뉴에서 끝낼 때(TERM) ${MS}ms 안에 저장하고 종료" '[ $MS -lt 4000 ] && tr -d " \n" < "$A/state.json" | grep -q "\"favorites\":\[[^]]*radio:two" && ! pgrep -f "$W/real" > /dev/null'
ok "기록에 방송 주소가 없음" '! grep -rq "http" "$A/log.txt" "$A/log-old.txt" "$A/state.json"'

# 휴대폰 대신 curl로 채널 추가 화면에 접속한다
SCRIPT="wait:500,Start,Down,Down,A,A,wait:500,state,wait:8000,B,wait:300,state" HOME=$C SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy bash "$C/store/tiles/Banana Air.sh" & L=$!
for i in $(seq 100); do U=$(grep -o 'phone=http[^ ]*' "$A/log.txt" 2>/dev/null | cut -d= -f2-); [ -n "$U" ] && break; sleep 0.2; done
R=$(curl -s -m 10 -o /dev/null -w '%{http_code}' --form-string kind=radio --form-string url=http://localhost:8690/c/i/new.mp3 --form-string name=새방송 "$U/add"; curl -s -m 10 "$U" | grep -c 새방송; curl -s -m 10 -o /dev/null -w '%{http_code}' "${U%?}")
wait $L
ok "휴대폰 페이지로 채널 추가, 틀린 번호는 거부" '[ "$R" = "3031
404" ] && grep -q "새방송" "$A/phone-radio.m3u" && cmp -s "$A/radio.m3u" "$W/radio.before"'
rm -f "$C/store/tiles/Banana Air.sh" "$C/store/tiles/media/box/Banana Air.png"; rm -rf "$C/store/apps/bananaair"
ok "안내대로 지우면 앱 파일이 남지 않음" '[ -z "$(find "$C/store" -type f)" ] && [ -f "$A/radio.m3u" ]'
kill $SRV
if [ $bad = 0 ]; then rm -rf "$W"; else echo "기록: $W"; tail -20 "$A/log.txt"; fi
exit $bad
