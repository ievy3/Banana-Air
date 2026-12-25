#!/bin/bash
# 의존성 빌드: Mbed TLS(정적) → FFmpeg(공유), 그리고 링크와 시험에 쓰는 SDL2.
#   scripts/build-deps.sh x86_64    PC에서 시험할 때
#   scripts/build-deps.sh aarch64   RG DS, RG DS Plus
# 원본은 .deps/dl 에 있어야 한다(버전과 주소는 docs/BUILD.md). 중간 파일은 $BA_BUILD(기본 /tmp/banana-air-build),
# 결과는 .deps/<arch> 에 놓는다.
set -euo pipefail
renice -n 10 $$ > /dev/null || true	# 다른 작업을 방해하지 않게
ARCH=${1:?x86_64 또는 aarch64}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
B=${BA_BUILD:-/tmp/banana-air-build}
DL=$ROOT/.deps/dl
W=$B/$ARCH
P=$W/prefix
J=${JOBS:-6}
mkdir -p "$W" "$P"

(cd "$DL" && sha256sum -c "$ROOT/scripts/deps.sha256" --ignore-missing --quiet)

# 원본은 두 아키텍처가 함께 쓴다. 동시에 실행해도 한 번만 푼다
exec 9>"$B/lock"
flock 9
unpack() {
	[ -f "$B/src/$1/.unpacked" ] && return 0
	mkdir -p "$B/src/$1"
	tar -xf "$DL/$2" -C "$B/src/$1" --strip-components=1
	touch "$B/src/$1/.unpacked"
}
unpack sdl2 SDL2-2.32.10.tar.gz
unpack mbedtls mbedtls-3.6.8.tar.bz2
unpack ffmpeg ffmpeg-7.1.3.tar.xz
unpack projectm libprojectM-4.1.8.tar.gz
# 4.1.8 always draws to the screen. This lets it draw into a texture, as 4.2 does
grep -q projectm_opengl_render_frame_fbo "$B/src/projectm/src/libprojectM/ProjectMCWrapper.cpp" || patch -s -d "$B/src/projectm" -p1 < "$ROOT/packaging/projectm-fbo.patch"
# 이미 고친 파일은 건드리지 않아야 다시 실행할 때 빌드가 되풀이되지 않는다
patch_src() {	# 파일, 고친 뒤에 있어야 하는 글, sed 식
	local f=$B/src/ffmpeg/libavformat/$1
	grep -qF -- "$2" "$f" || sed -i "$3" "$f"
	grep -qF -- "$2" "$f" || { echo "패치 실패: $1"; exit 1; }
}
# 인증서 검증을 기본으로 켠다. 앱도 연결마다 켜지만, 빠뜨린 경로가 있어도 검증 없이 열리지 않게 한다
patch_src tls.h '{ .i64 = 1 }, 0, 1, .flags = TLS_OPTFL }, \' '/"tls_verify"/s/{ \.i64 = 0 }/{ .i64 = 1 }/'
# 주소가 IP인 서버도 인증서의 이름(IP SAN)을 대조한다. 원래는 발급자만 확인하고 넘어간다
patch_src tls_mbedtls.c 'if (!shr->listen) {' 's/if (!shr->listen && !shr->numerichost) {/if (!shr->listen) {/'
# 리디렉션도 http, https만 따라간다. 원래는 ftp:// 같은 주소도 HTTP로 바꿔 연다
patch_src http.c 'return AVERROR(EPERM); /* banana-air */' '/if (redirects++ >= MAX_REDIRECTS)/i\        if (strncmp(s->new_location, "http://", 7) \&\& strncmp(s->new_location, "https://", 8))\n            return AVERROR(EPERM); /* banana-air */'
# 나누어 보내는(chunked) 응답이 도중에 끊기면 오류로 알린다. 원래는 끝까지 받은 것과 구별되지 않아 반쪽 목록을 다 받은 것으로 안다.
# 길이를 알려 주지 않고 연결을 닫아 끝내는 응답은 거꾸로 정상으로 끝낸다
patch_src http.c 'return err == AVERROR_EOF ? AVERROR(EIO) : err;' '/char line\[32\];/,/skip CR LF from last chunk/s/return err;/return err == AVERROR_EOF ? AVERROR(EIO) : err;/'
patch_src http.c '(s->chunksize != UINT64_MAX || target_end != UINT64_MAX) && s->off < target_end' '/if ((!len || len == AVERROR_EOF) &&/{n;s/(!s->willclose || s->chunksize == UINT64_MAX)/(s->chunksize != UINT64_MAX || target_end != UINT64_MAX)/}'
# 묻지 않았는데도 재생목록을 gzip으로 보내는 서버가 있어 zlib을 켠다. 압축된 응답은
# 깨졌으면 바로 오류로 끝내고(원래는 0바이트를 읽었다며 헛돈다), 끝나기 전에 끊기면 끊긴 것으로 알리고(원래는 다 받은 것과 구별되지 않는다),
# 길이를 모른다고 답하고(원래는 압축된 길이를 준다), 되감을 수 없는 것으로 다룬다
patch_src http.c 'inflateEnd(&s->inflate_stream); /* banana-air */' '/^static int parse_content_encoding/,/^}/s|inflateEnd(&s->inflate_stream);|inflateEnd(\&s->inflate_stream); /* banana-air */\n        s->inflate_stream.avail_in = 0;|'
patch_src http.c 's->compressed != 2 && (!read || read == AVERROR_EOF)' '/^static int http_buf_read_compressed/,/^}/s/            return read;/            return s->compressed != 2 \&\& (!read || read == AVERROR_EOF) ? AVERROR(EIO) : read;/'
patch_src http.c 's->compressed = 2; /* banana-air */' '/^static int http_buf_read_compressed/,/^}/s|^    return size - s->inflate_stream.avail_out;|    if (ret == Z_STREAM_END) {\n        s->compressed = 2; /* banana-air */\n        s->inflate_stream.avail_in = 0;\n    } else if (ret != Z_OK)\n        return AVERROR_INVALIDDATA;\n\n&|'
patch_src http.c 'whence == SEEK_END)) return AVERROR(ENOSYS); /* banana-air */' '/^static int64_t http_seek_internal(.*$/,/^}/s~^    if (whence == AVSEEK_SIZE)~#if CONFIG_ZLIB\n    if (s->compressed \&\& (whence == AVSEEK_SIZE || whence == SEEK_END)) return AVERROR(ENOSYS); /* banana-air */\n#endif\n&~'
patch_src http.c 'if (s->compressed) h->is_streamed = 1; /* banana-air */' 's|^    if (s->new_location)$|#if CONFIG_ZLIB\n    if (s->compressed) h->is_streamed = 1; /* banana-air */\n#endif\n&|'
# 여는 데 실패하면 압축 풀기에 쓰던 메모리도 돌려준다. 원래는 압축된 403, 404 응답마다 7KB쯤 샌다
patch_src http.c '/* banana-air: open failed */' '/^bail_out:$/{n;s|$|\n#if CONFIG_ZLIB\n        inflateEnd(\&s->inflate_stream); /* banana-air: open failed */\n#endif|}'
# 압축은 http.c에서만 푼다. MP4와 ID3의 압축된 머리는 작은 파일로 메모리를 2GB까지 쓰게 할 수 있어 zlib을 켜기 전처럼 받지 않는다
patch_src mov.c '#if 0 /* banana-air */' 's|^#if CONFIG_ZLIB$|#if 0 /* banana-air */|'
patch_src id3v2.c 'if (tencr || tcomp) { /* banana-air */' 's~^#if CONFIG_ZLIB$~#if 0 /* banana-air */~; s~if (tencr || (!CONFIG_ZLIB && tcomp)) {~if (tencr || tcomp) { /* banana-air */~'
# 이전 연결을 정리하는 동안 새 연결을 열 수 있어서 스레드 잠금이 필요하다
python3 "$B/src/mbedtls/scripts/config.py" -f "$B/src/mbedtls/include/mbedtls/mbedtls_config.h" set MBEDTLS_THREADING_C
python3 "$B/src/mbedtls/scripts/config.py" -f "$B/src/mbedtls/include/mbedtls/mbedtls_config.h" set MBEDTLS_THREADING_PTHREAD
flock -u 9

CM=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$P" -DCMAKE_INSTALL_LIBDIR=lib)
FF=()
if [ "$ARCH" = aarch64 ]; then
	T=aarch64-linux-gnu
	CM+=(-DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64 -DCMAKE_C_COMPILER=$T-gcc
		-DCMAKE_C_FLAGS=-mcpu=cortex-a55 -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER)
	FF+=(--enable-cross-compile --cross-prefix=$T- --arch=aarch64 --target-os=linux --cpu=cortex-a55 --pkg-config=pkg-config)
else
	FF+=(--disable-x86asm)
fi

if [ ! -f "$P/lib/libmbedtls.a" ]; then
	cmake -S "$B/src/mbedtls" -B "$W/mbedtls" "${CM[@]}" -DENABLE_PROGRAMS=OFF -DENABLE_TESTING=OFF -DGEN_FILES=OFF \
		-DCMAKE_POSITION_INDEPENDENT_CODE=ON -DMBEDTLS_FATAL_WARNINGS=OFF > "$W/mbedtls.log" 2>&1
	ninja -C "$W/mbedtls" -j"$J" install >> "$W/mbedtls.log" 2>&1
fi
echo "$ARCH mbedtls ok"

# 헤더와 링크용이다. 기기에서는 두 패널과 입력 패치가 들어간 BananaOS의 SDL2를 쓰므로 설치 ZIP에는 넣지 않는다
if [ ! -f "$P/lib/libSDL2-2.0.so.0" ]; then
	cmake -S "$B/src/sdl2" -B "$W/sdl2" "${CM[@]}" -DSDL_STATIC=OFF -DSDL_TEST=OFF -DSDL_X11=OFF -DSDL_WAYLAND=OFF \
		-DSDL_VULKAN=OFF -DSDL_KMSDRM=OFF -DSDL_PIPEWIRE=OFF -DSDL_PULSEAUDIO=OFF -DSDL_ALSA=OFF -DSDL_OFFSCREEN=ON \
		-DSDL_DUMMYAUDIO=ON -DSDL_DISKAUDIO=ON > "$W/sdl2.log" 2>&1
	ninja -C "$W/sdl2" -j"$J" install >> "$W/sdl2.log" 2>&1
fi
echo "$ARCH sdl2 ok"

# The MilkDrop visuals. It uses the OpenGL ES 3 of BananaOS
if [ ! -f "$P/lib/libprojectM-4.so.4" ]; then
	PM=()
	[ "$ARCH" = aarch64 ] && PM+=(-DCMAKE_CXX_COMPILER=aarch64-linux-gnu-g++ -DCMAKE_CXX_FLAGS=-mcpu=cortex-a55)
	cmake -S "$B/src/projectm" -B "$W/projectm" "${CM[@]}" "${PM[@]}" -DENABLE_GLES=ON -DENABLE_PLAYLIST=OFF -DENABLE_SYSTEM_PROJECTM_EVAL=OFF -DBUILD_SHARED_LIBS=ON \
		-DCMAKE_SHARED_LINKER_FLAGS="-static-libstdc++ -static-libgcc" > "$W/projectm.log" 2>&1
	ninja -C "$W/projectm" -j"$J" install >> "$W/projectm.log" 2>&1
fi
echo "$ARCH projectm ok"

mkdir -p "$W/ffmpeg"
cd "$W/ffmpeg"
# 고르는 것이 바뀌면 다시 설정한다. 설정만 옛것으로 남으면 zlib이 빠진 채로 묶인다
if ! grep -q '^CONFIG_ZLIB=yes' ffbuild/config.mak 2> /dev/null; then
	export PKG_CONFIG_LIBDIR="$P/lib/pkgconfig"
	"$B/src/ffmpeg/configure" --prefix="$P" "${FF[@]}" --enable-version3 --enable-shared --disable-static --enable-pic \
		--disable-autodetect --disable-everything --disable-programs --disable-doc --disable-avdevice --disable-avfilter \
		--disable-postproc --disable-debug --enable-pthreads --enable-network --enable-mbedtls --enable-zlib \
		--extra-cflags="-I$P/include" --extra-ldflags="-L$P/lib" \
		--enable-protocol=http,https,tcp,tls,crypto \
		--enable-demuxer=hls,mpegts,mov,aac,mp3,ogg,flac,ac3,eac3 \
		--enable-decoder=h264,hevc,mpeg1video,mpeg2video,aac,aac_latm,mp3float,mp2float,ac3,eac3,vorbis,opus,flac \
		--enable-parser=h264,hevc,mpegvideo,aac,aac_latm,mpegaudio,ac3,vorbis,opus,flac \
		--enable-bsf=h264_mp4toannexb,hevc_mp4toannexb,aac_adtstoasc,extract_extradata > "$W/ffmpeg.log" 2>&1
fi
make -j"$J" install >> "$W/ffmpeg.log" 2>&1
echo "$ARCH ffmpeg ok"

mkdir -p "$ROOT/.deps/$ARCH"
cp -rL "$P/include" "$ROOT/.deps/$ARCH/"
mkdir -p "$ROOT/.deps/$ARCH/lib"
cp -L "$P"/lib/lib{avcodec,avformat,avutil,swresample,swscale}.so.*[0-9] "$ROOT/.deps/$ARCH/lib/" 2>/dev/null || true
cp -L "$P"/lib/libSDL2-2.0.so.0 "$ROOT/.deps/$ARCH/lib/"
cp -L "$P"/lib/libprojectM-4.so.4 "$ROOT/.deps/$ARCH/lib/"
# 긴 버전 이름(libavcodec.so.61.19.101)의 사본은 필요 없다
find "$ROOT/.deps/$ARCH/lib" -name '*.so.*.*.*' -delete
cp "$W/ffmpeg/ffbuild/config.mak" "$ROOT/.deps/$ARCH/ffmpeg-config.mak"
ls "$ROOT/.deps/$ARCH/lib"
