#!/bin/bash
# 설치 ZIP 만들기: scripts/package.sh. 먼저 build-deps.sh aarch64, build-sender.sh, build.sh aarch64 를 실행한다.
# 카드의 맨 위에 풀면 되는 구조로 dist/ 에 만든다. 사용자의 채널과 상태가 있는 banana/air 는 넣지 않는다.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
B=${BA_BUILD:-/tmp/banana-air-build}
APP=$B/aarch64/app
VERSION=$(cat "$ROOT/VERSION")
STAGE=$(mktemp -d /tmp/banana-air-package-XXXXXX)
trap 'rm -rf "$STAGE"' EXIT
P=$STAGE/store/tiles		# 앱 메뉴의 항목. 다른 앱과 함께 쓰는 gamelist.xml은 덮어쓰지 않게 넣지 않는다
G=$STAGE/store/apps/bananaair
mkdir -p "$G"/{bin,lib,samples,licenses} "$P/media/box"

cp "$ROOT/packaging/store/Banana Air.sh" "$P/"
cp "$ROOT/packaging/store/"{launch,run,put}.sh "$G/"
cp "$APP/bin/banana-air" "$G/bin/"
[ -f "$ROOT/.deps/aarch64/bin/cliairplay" ] || { echo "no cliairplay. Run scripts/build-sender.sh first" >&2; exit 1; }
cp "$ROOT/.deps/aarch64/bin/cliairplay" "$G/bin/"
for l in libavformat.so.61 libavcodec.so.61 libavutil.so.59 libswresample.so.5 libswscale.so.8 libprojectM-4.so.4; do cp "$ROOT/.deps/aarch64/lib/$l" "$G/lib/"; done
aarch64-linux-gnu-strip --strip-unneeded "$G"/bin/* "$G"/lib/*
cp -r "$APP/share" "$G/share"
rm -f "$G/share/.stamp"
# 그림이 빠져도 앱은 빈자리로 켜지므로 여기서 막는다
for f in "$ROOT"/assets/radio/*.png; do
	n=radio-$(basename "$f" .png).img
	[ -s "$G/share/images/$n" ] || { echo "라디오 그림이 없음: $n" >&2; exit 1; }
done
cp "$ROOT/packaging/samples/"*.m3u "$G/samples/"
# 메뉴용 그림은 다른 앱과 크기가 맞게 둘레를 비운 것이다
cp "$ROOT/assets/launcher/Banana Air.png" "$P/media/box/Banana Air.png"
# 안내문: 영어가 README.md다. 링크를 ZIP 안의 이름으로 바꾼다. 깃허브 첫 화면의 README는 넣지 않는다
guide() {
	sed -E -e 's#\(guide\.md\)#(README.md)#' -e 's#\(guide\.(ko|zh-CN)\.md\)#(README.\1.md)#g' "$ROOT/docs/$1" > "$G/$2"
	! grep -qE '^!\[|\]\((guide|\.\./|docs/|img/)' "$G/$2"
}
guide guide.ko.md README.ko.md
guide guide.md README.md
guide guide.zh-CN.md README.zh-CN.md
cp "$ROOT/docs/TEST-RESULTS.md" "$G/"
if grep -nE '@[0-9A-Za-z]+' "$G/TEST-RESULTS.md"; then echo "시험 결과에 채우지 않은 칸이 있음" >&2; exit 1; fi
echo "$VERSION" > "$G/VERSION"

# 라이선스와, FFmpeg에서 바꾼 부분
F=$B/src/ffmpeg
cp "$ROOT/packaging/licenses/NOTICE.txt" "$G/licenses/"
cp "$ROOT/LICENSE" "$G/licenses/Banana-Air-LICENSE.txt"
cp "$ROOT/packaging/licenses/Unicode-LICENSE.txt" "$G/licenses/"
cp -r "$ROOT/assets/fonts/NotoSansCJK-LICENSE.txt" "$ROOT/assets/fonts/Galmuri-LICENSE.txt" "$ROOT/assets/fonts/fusion-pixel-licenses" "$G/licenses/"
cp "$B/src/projectm/LICENSE.txt" "$G/licenses/projectM-LICENSE.txt"
cp "$ROOT/packaging/projectm-fbo.patch" "$G/licenses/projectM-changes.patch"
cp "$F/COPYING.LGPLv3" "$G/licenses/FFmpeg-COPYING.LGPLv3.txt"
cp "$F/COPYING.GPLv3" "$G/licenses/FFmpeg-COPYING.GPLv3.txt"
cp "$B/src/mbedtls/LICENSE" "$G/licenses/MbedTLS-LICENSE.txt"
sed -n '2,/^ \*\//{ /^ \*\//d; s/^ \* \{0,1\}//; p }' "$ROOT/src/third_party/qrcodegen.hpp" > "$G/licenses/QR-Code-generator-LICENSE.txt"
mkdir -p "$STAGE/orig"
tar -xf "$ROOT/.deps/dl/ffmpeg-7.1.3.tar.xz" -C "$STAGE/orig" --strip-components=2 ffmpeg-7.1.3/libavformat/{http.c,id3v2.c,mov.c,tls.h,tls_mbedtls.c}
for f in http.c id3v2.c mov.c tls.h tls_mbedtls.c; do
	diff -u --label "a/libavformat/$f" --label "b/libavformat/$f" "$STAGE/orig/$f" "$F/libavformat/$f" || [ $? = 1 ]
done > "$G/licenses/FFmpeg-changes.patch"
rm -rf "$STAGE/orig"
[ -s "$G/licenses/FFmpeg-changes.patch" ]
# The AirPlay sender: GPL, so its build script and the notices of all its parts go along
cp "$B/src/airplay-cli/LICENSE" "$G/licenses/cliairplay-GPLv3.txt"
cp "$B/src/airplay-cli/LICENSE-LGPL-2.1" "$G/licenses/cliairplay-LGPLv2.1.txt"
cp "$B/src/airplay-cli/THIRD_PARTY_NOTICES.md" "$G/licenses/cliairplay-NOTICES.md"
cp "$ROOT/scripts/build-sender.sh" "$G/licenses/cliairplay-build.sh"
cp "$ROOT/scripts/build-deps.sh" "$G/licenses/FFmpeg-build.sh"		# LGPL: 바꾼 소스와 함께 빌드하는 방법도 준다

# 기기에 있어야 하는 라이브러리 말고 다른 것을 찾지 않는지 본다
need=$(aarch64-linux-gnu-readelf -d "$G"/bin/* "$G"/lib/* | sed -n 's/.*NEEDED.*\[\(.*\)\]/\1/p' | sort -u)
grep -qx 'libz.so.1' <<< "$need" || { echo "zlib 없이 빌드한 FFmpeg. scripts/build-deps.sh aarch64를 먼저 실행" >&2; exit 1; }
for n in $need; do
	[ -f "$G/lib/$n" ] && continue
	case $n in libc.so.6|libm.so.6|ld-linux-aarch64.so.1|libSDL2-2.0.so.0|libfreetype.so.6|libz.so.1|libEGL.so.1|libGLESv2.so.2) ;; *) echo "예상하지 않은 라이브러리: $n"; exit 1 ;; esac
done

mkdir -p "$ROOT/dist"
OUT=$ROOT/dist/Banana-Air-v$VERSION-rgds.zip
ZIP=$STAGE.zip		# 도중에 끊겨도 dist/에 반쪽 파일이 남지 않게 다 쓰고 옮긴다
trap 'rm -rf "$STAGE" "$ZIP" "$OUT.new"' EXIT
python3 - "$STAGE" "$ZIP" <<'PY'
import os, sys, zipfile
root, out = sys.argv[1:]
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for d, dirs, files in os.walk(root):
        dirs.sort()
        for f in sorted(files):
            p = os.path.join(d, f)
            rel = os.path.relpath(p, root)
            i = zipfile.ZipInfo(rel, (2026, 1, 1, 0, 0, 0))      # 같은 파일이면 같은 ZIP이 나온다
            i.compress_type = zipfile.ZIP_DEFLATED
            i.create_system = 3
            i.external_attr = (0o100755 if rel.endswith(".sh") or "/bin/" in rel or "/lib/" in rel else 0o100644) << 16
            with open(p, "rb") as s:
                z.writestr(i, s.read())
PY
python3 -m zipfile -t "$ZIP" > /dev/null
cp "$ZIP" "$OUT.new"
mv "$OUT.new" "$OUT"
sha256sum "$OUT" | sed "s#$ROOT/##"
python3 -m zipfile -l "$OUT"
