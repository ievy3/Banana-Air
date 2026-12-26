#!/bin/bash
# 모의 재생기로 주요 화면을 찍는다: tests/ui-shots.sh <실행 파일> <출력 폴더>
# 테마와 언어마다 640x480(RG DS)과 1024x768(RG DS Plus)을 함께 돌려 <출력>/<테마>/<언어>/<해상도>에 둔다.
# 일부만 볼 때는 BA_THEMES=wave BA_LANGS="zh ko"처럼 정한다.
set -u
BIN=$1 OUT=$2 HERE=$(cd "$(dirname "$0")" && pwd)
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
run() {	# 크기 이름 목록 순서
	local d o=$OUT/$theme/$lang/$1; d=$(mktemp -d /tmp/banana-air-ui-XXXXXX)
	[ -n "$3" ] && cp "$3"/*.m3u "$d/"
	printf '{"version":1,"settings":{"language":"%s","theme":"%s"}}' "$lang" "$theme" > "$d/state.json"
	[ $2 = phone ] && printf '#EXTM3U\n#EXTINF:-1 group-title="Jazz",Banana Jazz FM\nhttp://example.invalid/jazz\n' > "$d/phone-radio.m3u"
	mkdir -p "$o"
	"$BIN" --mock --dir "$d" --size "$1" --shots "$o" --script "$4" > "$o/$2.log" 2>&1 || echo "실패 $theme $lang $1 $2"
	rm -rf "$d"
}
for theme in ${BA_THEMES:-night dial wave black white}; do
for lang in ${BA_LANGS:-en zh ko}; do
lists=$HERE/lists; [ $lang = ko ] || lists=$lists/$lang
# 검색에서 처음 칠 글자: ㅅ, C, Y
case $lang in ko) find=Right,Right,Right,Right,Right,Right;; en) find=Right,Right;; zh) find=Down,Down,Right,Right,Right,Right;; esac
for size in 640x480 1024x768; do
	run $size empty "" "shot:01-empty,B,shot:02-exit" &
	run $size tv "$lists" "wait:4200,shot:03-list,X,Down,A,shot:04-connecting,wait:1400,shot:05-tv-new,wait:3200,shot:06-tv,Select,Down,Down,shot:07-list-playing,Down,Down,Down,Start,Down,A,shot:08-detail,B,shot:30-list-long,A,wait:900,shot:31-player-long,Left,wait:100,shot:42-volume" &
	run $size radio "$lists" "R,X,Down,Down,A,wait:900,shot:09-radio,Left,Left,L,wait:900,shot:10-radio-notitle,Select,Up,L,X,R,R,wait:1900,shot:11-favorites,Y,Down,shot:12-groups,B,Start,Down,Down,Down,Down,A,shot:13-settings,A,shot:68-general,B,Down,shot:69-display-selected,A,Down,shot:70-accent,A,shot:71-accent-off,A,Down,shot:96-radio-picture,A,shot:97-radio-still,A,B,Down,A,shot:72-sound,B,B,Start,shot:14-menu,Down,Down,Down,A,shot:15-report" &
	run $size more "$lists" "wait:4200,Down,Down,Down,Down,Down,Down,shot:32-idle-long,Up,Up,Up,Up,Up,Up,X,A,wait:4200,shot:33-player-favorite,Up,wait:100,shot:60-tv-fill,Up,wait:2700,Select,shot:34-cursor-playing,Down,Down,A,wait:900,shot:35-tv43-new" &
	run $size phone "$lists" "wait:4200,A,wait:900,Select,Start,Down,Down,A,A,wait:200,shot:27-phone,B,R,Up,Up,Up,Up,Up,Up,Down,Down,Down,Down,Down,Down,Down,Start,Down,A,shot:28-detail-added,X,shot:29-delete,B,B,state" &
	run $size find "$lists" "wait:4200,A,wait:900,Start,A,wait:100,shot:37-search,$find,A,shot:38-search-typed,Start,Down,shot:39-search-results,Start,A,A,A,A,shot:40-search-none,B,Start,Down,Down,Down,Down,A,Down,Down,A,Down,Right,Right,shot:41-sleep,state" &
	run $size lists "$lists" "wait:4200,Start,Down,Down,A,shot:43-add,Down,A,shot:44-countries,R,R,Down,Down,shot:45-countries-letter,A,wait:200,shot:46-add-loading,Down,Down,Down,A,shot:47-list-loading,wait:1700,shot:48-list,Down,A,shot:49-list-delete,A,shot:50-add-list,B,wait:4200,Y,shot:51-groups-mixed,R,Down,A,shot:52-country,A,wait:900,shot:53-country-player,Select,Start,Down,A,shot:54-detail-list,state" &
	run $size stations "$lists" "wait:4200,Start,Down,Down,A,Down,Down,Down,shot:55-add-radio,A,shot:56-radio-countries,A,wait:1900,shot:57-radio-added,B,wait:4200,shot:58-radio-by-country,A,wait:900,shot:59-radio-player,state" &
	run $size update "$lists" "wait:4200,Start,Down,Down,Down,Down,A,Down,Down,Down,A,A,wait:1300,shot:62-update-found,B,shot:63-settings-new,A,A,wait:1500,shot:64-update-loading,B,B,wait:2600,shot:65-update-said,Start,Down,Down,Down,Down,A,Down,Down,Down,A,shot:66-update-ready,Down,shot:67-update-auto,state" &
	run $size fail "$lists" "Down,Down,A,wait:4000,shot:16-tv43,wait:100,Select,Down,Down,A,wait:900,shot:17-waiting,Select,Down,A,wait:900,shot:18-denied,Select,shot:19-list-failed" &
	run $size tabs "$lists" "wait:4200,R,R,shot:20-no-favorites,R,shot:21-no-recent,L,L,L,Start,Down,A,shot:22-detail-tv,B,Start,Down,Down,Down,Down,A,Down,Down,Down,A,shot:61-updates,Down,Down,A,shot:36-credits,B,B,B,Start,Down,Down,Down,Down,Down,Down,A,shot:23-exit,A,Down,Down,Down,Down,Down,A,wait:900,shot:24-refused,B,Select,shot:25-player-failed,Select,Up,Up,A,wait:900,A,shot:26-player-stopped" &
	run $size output "$lists" "R,A,wait:900,shot:73-output-button,tap:300:112,shot:74-output,Down,A,shot:75-looking,wait:900,shot:76-receivers,Down,shot:77-receiver-code,Down,Down,A,wait:200,shot:78-chosen,wait:4200,tap:300:112,shot:79-output-airplay,A,wait:900,shot:80-receiver-chosen,B,B,Start,Down,Down,Down,Down,A,Down,Down,shot:94-sound-selected,A,Down,Down,shot:81-sound-airplay,A,B,shot:95-back-to-sound,state" &
	run $size bluetooth "$lists" "wait:4200,A,wait:900,shot:82-output-tv,tap:300:112,Down,Down,shot:83-output-blue,A,Right,shot:84-blue-ask,A,wait:200,shot:85-blue-searching,wait:1500,shot:86-blue-list,Down,shot:87-blue-pair,A,wait:200,shot:88-blue-busy,wait:1500,shot:89-blue-playing,tap:300:112,shot:90-output-connected,Up,Up,shot:91-output-drop,Down,Down,A,wait:1500,shot:92-blue-connected,A,wait:200,shot:93-blue-swap,B,B,B,state" &
done
wait	# 언어를 하나씩 돌린다. 한꺼번에 띄우면 늦게 뜬 화면이 다음 상태로 찍힌다
done
done
grep -h -E 'error|실패|unknown step' "$OUT"/*/*/*/*.log
exit 0
