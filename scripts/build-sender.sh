#!/bin/bash
# Builds cliairplay, the program that sends the radio to AirPlay speakers: scripts/build-sender.sh
# It is a program of its own under the GPL 3.0. Everything is compiled from source, at fixed commits; the ready-made
# libraries in libraop's submodules are not used. The result goes to .deps/aarch64/bin.
set -euo pipefail
renice -n 10 $$ > /dev/null || true
ROOT=$(cd "$(dirname "$0")/.." && pwd)
B=${BA_BUILD:-/tmp/banana-air-build}
S=$B/src/airplay-cli
T=aarch64-linux-gnu
VERSION=0.5.34
SENDER=30e4441		# and what it pins itself: libraop and its parts, and FFmpeg for the AAC encoder
ALAC=30e5265

for f in /usr/lib/$T/libcrypto.a /usr/include/$T/openssl/opensslconf.h; do
	[ -f "$f" ] || { echo "missing $f: install libssl-dev:arm64" >&2; exit 1; }
done
mkdir -p "$B/src"
if [ ! -f "$S/.ready" ]; then
	rm -rf "$S" "$B/src/alac"
	git clone -q https://github.com/music-assistant/airplay-cli "$S"
	git -C "$S" checkout -q $SENDER
	git -C "$S" submodule --quiet update --init libraop
	git -C "$S/libraop" submodule --quiet update --init crosstools curve25519 dmap-parser libcodecs libmdns
	git clone -q https://github.com/philippe44/alac "$B/src/alac"
	git -C "$B/src/alac" checkout -q $ALAC
	touch "$S/.ready"
fi

cd "$S"
C=libraop/libcodecs/targets/linux/aarch64 M=libraop/libmdns/targets/linux/aarch64 O=libraop/libopenssl/targets/linux/aarch64
if [ ! -f "$S/.libs" ]; then
	rm -rf "$C" "$M" "$O" "$B/alac"
	mkdir -p "$C" "$M" "$O/include/openssl" "$B/alac"
	for f in "$B"/src/alac/codec/*.c "$B"/src/alac/codec/*.cpp; do
		case $f in *.c) cc=$T-gcc ;; *) cc=$T-g++ ;; esac
		$cc -O2 -fPIC -w -c "$f" -o "$B/alac/$(basename "$f").o"
	done
	$T-ar rcs "$C/libcodecs.a" "$B"/alac/*.o
	# Only pairing with old Apple TVs looks for speakers by itself. The app finds them on its own and doesn't use that
	printf 'void *mdnssd_init(void) { return 0; }\nint mdnssd_query(void) { return 0; }\nvoid mdnssd_close(void) {}\n' > "$B/alac/none.c"
	$T-gcc -c "$B/alac/none.c" -o "$B/alac/none.obj"
	$T-ar rcs "$M/libmdns.a" "$B/alac/none.obj"
	cp /usr/include/openssl/* /usr/include/$T/openssl/* "$O/include/openssl/"
	cp /usr/lib/$T/libcrypto.a "$O/libopenssl.a"
	cp "$($T-g++ -print-file-name=libstdc++.a)" .		# the linker looks here first, so it isn't taken from the device
	touch "$S/.libs"
fi
make -j"${JOBS:-6}" HOST=linux PLATFORM=aarch64 CC=$T-gcc CXX=$T-g++ STATIC=1 VERSION=$VERSION EXTRA_LDFLAGS="-static-libstdc++ -static-libgcc" > "$B/sender.log" 2>&1 || { tail -40 "$B/sender.log"; exit 1; }
mkdir -p "$ROOT/.deps/aarch64/bin"
cp bin/cliairplay-linux-aarch64 "$ROOT/.deps/aarch64/bin/cliairplay"
echo "cliairplay $VERSION ok"
