#!/bin/bash
# 화면을 고친 뒤 한 번에 확인한다: scripts/ui-check.sh [ko|en|zh|all] [night|dial|wave|black|white|all]   기본은 ko와 모든 테마
# 빌드하고, 문구 너비와 동작을 시험하고, 주요 화면을 out/ui에 PNG로 저장한다.
set -uo pipefail
LANGS=${1:-ko}; [ "$LANGS" = all ] && LANGS="en zh ko"
for l in $LANGS; do case $l in ko|en|zh) ;; *) echo "언어는 ko, en, zh, all 가운데 하나"; exit 2 ;; esac; done
THEMES=${2:-all}; [ "$THEMES" = all ] && THEMES="night dial wave black white"
for t in $THEMES; do case $t in night|dial|wave|black|white) ;; *) echo "테마는 night, dial, wave, black, white, all 가운데 하나"; exit 2 ;; esac; done
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT" || exit 2
if [ ! -d .deps/x86_64/lib ]; then
	echo ".deps/x86_64가 없습니다. git에 넣지 않는 폴더라 worktree나 새로 받은 사본에는 없습니다."
	echo "원래 폴더에서 작업하거나 docs/BUILD.md를 보고 scripts/build-deps.sh x86_64를 돌리세요."
	exit 2
fi
renice -n 5 $$ > /dev/null || true
scripts/build.sh x86_64 || { echo "실패: 빌드"; exit 1; }
echo "빌드 끝 (${SECONDS}초)"
APP=${BA_BUILD:-/tmp/banana-air-build}/x86_64/app
W=$(mktemp -d /tmp/banana-air-check-XXXXXX)
trap 'rm -rf "$W"' EXIT
"$APP/core-test" > "$W/core" 2>&1 & P1=$!
"$APP/text-test" assets/fonts > "$W/text" 2>&1 & P2=$!
python3 tests/input_test.py "$APP/bin/banana-air" > "$W/input" 2>&1 & P3=$!
BA_LANGS=$LANGS BA_THEMES=$THEMES tests/ui-shots.sh "$APP/bin/banana-air" "$W/shots" > "$W/shots.log" 2>&1 & P4=$!
bad=0
result() {	# 이름 끝난 값 기록
	if [ "$2" = 0 ]; then echo "통과  $1: $(tail -n 1 "$3") (${SECONDS}초)"
	else bad=1; echo "실패  $1"; grep -E '실패|error|Error|assert' "$3" | head -n 20 || tail -n 20 "$3"; fi
}
wait $P1; result "동작 규칙(core-test)" $? "$W/core"
wait $P2; result "문구 너비(text-test)" $? "$W/text"
wait $P3; result "버튼과 터치(input_test)" $? "$W/input"
wait $P4
if [ -s "$W/shots.log" ]; then bad=1; echo "실패  화면 찍기"; head -n 20 "$W/shots.log"; fi
for t in $THEMES; do
	for l in $LANGS; do rm -rf "out/ui/$t/$l"; done
	if python3 tests/ui_png.py "$W/shots/$t" "out/ui/$t" > "$W/png" 2>&1; then echo "그림  $t $(cat "$W/png") -> out/ui/$t/<언어>/sheet-*.png, out/ui/$t/<언어>/<해상도>/*.png (${SECONDS}초)"
	else bad=1; echo "실패  $t PNG로 바꾸기"; tail -n 5 "$W/png"; fi
done
exit $bad
