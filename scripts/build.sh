#!/bin/bash
# 앱 빌드: scripts/build.sh x86_64|aarch64. 먼저 scripts/build-deps.sh로 의존성을 만든다.
set -euo pipefail
renice -n 10 $$ > /dev/null || true
ARCH=${1:?x86_64 또는 aarch64}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=${BA_BUILD:-/tmp/banana-air-build}/$ARCH/app
ARGS=(-DBA_DEPS="$ROOT/.deps/$ARCH" -DBA_FREETYPE="$(ls /usr/lib/$ARCH-linux-gnu/libfreetype.so.6)")
if [ "$ARCH" = aarch64 ]; then
	ARGS+=(-DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64 -DCMAKE_CXX_COMPILER=aarch64-linux-gnu-g++
		-DCMAKE_CXX_FLAGS=-mcpu=cortex-a55 -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER)
fi
mkdir -p "${OUT%/*}"
[ -f "$OUT/build.ninja" ] || cmake -S "$ROOT" -B "$OUT" -G Ninja "${ARGS[@]}" > "$OUT.cmake.log" 2>&1 || { cat "$OUT.cmake.log"; exit 1; }
ninja -C "$OUT" -j"${JOBS:-6}" | { grep -vE '^\[[0-9]+/[0-9]+\] (Building|Linking|Generating)' || true; }	# ninja가 실패하면 pipefail로 여기서 끝난다
echo "$OUT"
