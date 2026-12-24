#!/bin/bash
# 받아 둔 새 버전을 제자리에 넣는다: put.sh <앱 폴더>. 앱이 켜지기 전에 launch.sh가 부르고, 새 버전에 든 이 파일이 돈다.
# 옮기지 않고 덮어쓰고 VERSION을 맨 나중에 쓴다. 도중에 전원이 꺼져도 받아 둔 것이 .update에 그대로 있어 다음 실행이 다시 한다.
# 채널과 설정(banana/air)은 이 폴더에 없고, 여기서 건드리지도 않는다.
shopt -s globstar dotglob nullglob
drop() { rm -f "$U/ready"; sync; rm -rf "$U"; }
line() { head -n 1 "$1" 2>/dev/null | tr -d '\0\r'; }
swap() {	# 이름을 바꿔 넣어 반쪽 파일이 보이지 않게 한다
	cmp -s "$1" "$2" && return
	cp -f "$1" "$2.new" && sync || return 1
	chmod 755 "$2.new" 2>/dev/null
	mv -f "$2.new" "$2" && sync
}
put() {
	local D=$1 U=$1/.update f need=0 room from have new files=()
	local N=$U/store/apps/bananaair
	from=$(line "$U/ready"); new=$(line "$N/VERSION"); have=$(line "$D/VERSION")
	[ -n "$new" ] || { echo "nothing to install"; drop; return; }
	# 받은 뒤에 사용자가 다른 버전을 직접 풀어 넣었으면 그것을 둔다. 버전이 아닌 글은 쓰다가 끊긴 것이다
	if [[ $have =~ ^[0-9.]+$ && $have != "$from" && $have != "$new" ]]; then echo "$have was installed by hand, $new dropped"; drop; return; fi
	cd "$N" || return
	for f in **; do
		[ -f "$f" ] && ! cmp -s "$f" "$D/$f" || continue
		files+=("$f")
		need=$((need + $(stat -c %s "$f") / 1024 + 128))
	done
	# 자리가 모자라면 아무것도 바꾸지 않는다. 이미 시작한 것은 끝까지 한다
	room=$(df -Pk "$D" | awk 'END { print $4 }')
	if [ ! -e "$U/begun" ] && [ "$need" -gt "${room:-0}" ]; then echo "not enough space for $new"; drop; return; fi
	: > "$U/begun"; sync
	for f in "${files[@]}"; do
		case $f in VERSION | launch.sh) continue ;; esac
		mkdir -p "$D/$(dirname "$f")" && cp -f "$f" "$D/$f" || { echo "could not write $f"; return; }
	done
	cd "$D" || return
	for f in bin/** lib/** share/** licenses/** 사용안내.md 시험결과.md; do		# 새 버전에 없는 파일. 뒤의 둘은 0.1.0의 안내문 이름
		[ -f "$f" ] && [ ! -e "$N/$f" ] && rm -f "$f"
	done
	chmod 755 ./*.sh bin/* lib/* 2>/dev/null
	for f in "Banana Air.sh" "media/box/Banana Air.png"; do		# 앱 메뉴의 항목과 그림
		[ -f "$U/store/tiles/$f" ] && [ -f "$D/../../tiles/$f" ] && swap "$U/store/tiles/$f" "$D/../../tiles/$f"
	done
	sync
	swap "$N/launch.sh" "$D/launch.sh" && swap "$N/VERSION" "$D/VERSION" || { echo "could not finish $new"; return; }
	echo "$new installed over $from"
	drop
}
put "$1"; exit
