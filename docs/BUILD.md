# 빌드 방법

Ubuntu 24.04(또는 Windows의 WSL)에서 빌드합니다. PC에서 시험하는 x86_64와 기기에 넣는 aarch64를 같은 스크립트로 만듭니다.

## 준비

```bash
sudo apt install build-essential g++-aarch64-linux-gnu cmake ninja-build pkg-config python3 openssl \
  libfreetype-dev libfreetype-dev:arm64 zlib1g-dev zlib1g-dev:arm64
```

arm64 패키지는 `dpkg --add-architecture arm64`와 ports.ubuntu.com 저장소가 있어야 받을 수 있습니다.

아래 원본을 `.deps/dl`에 받습니다. `build-deps.sh`가 [해시](../scripts/deps.sha256)를 대조합니다.

| 원본 | 쓰는 곳 |
| --- | --- |
| [SDL2 2.32.10](https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz) | 헤더, 링크, PC 시험. ZIP에는 넣지 않음 |
| [FFmpeg 7.1.3](https://ffmpeg.org/releases/ffmpeg-7.1.3.tar.xz) | 재생기. 공유 라이브러리로 넣음 |
| [Mbed TLS 3.6.8](https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.8/mbedtls-3.6.8.tar.bz2) | HTTPS. FFmpeg 안에 정적으로 넣음 |
| [갈무리 2.40.4](https://github.com/quiple/galmuri/releases/download/v2.40.4/Galmuri-v2.40.4.zip) | 글꼴 세 개는 이미 `assets/fonts`에 있음 |
| [Fusion Pixel 2026.10.16](https://github.com/TakWolf/fusion-pixel-font), 12px proportional zh_hans | 중국어 글꼴. 이미 `assets/fonts`에 있음. BananaOS 소스에 든 것과 같은 파일 |
| [Noto Sans CJK KR 2.004](https://github.com/notofonts/noto-cjk/releases/tag/Sans2.004) Medium | 검정과 흰색 테마의 글꼴. 이미 `assets/fonts`에 있음 |

## 빌드와 설치 ZIP

```bash
scripts/build-deps.sh aarch64
scripts/build.sh aarch64
scripts/package.sh            # dist/Banana-Air-v0.11.1-rgds.zip
```

중간 파일은 `/tmp/banana-air-build`에 놓습니다. Windows 드라이브(`/mnt/...`)에서는 압축을 푸는 데만 몇 분이 걸리기 때문입니다. 다른 곳을 쓰려면 `BA_BUILD`를 정합니다.

## PC에서 실행

```bash
scripts/build-deps.sh x86_64
scripts/build.sh x86_64
/tmp/banana-air-build/x86_64/app/core-test
/tmp/banana-air-build/x86_64/app/text-test assets/fonts
BANANA_AIR_HOME=~/air /tmp/banana-air-build/x86_64/app/bin/banana-air --mock
```

동봉한 SDL2는 화면이 없는 시험용 드라이버만 들어 있습니다. 창으로 보려면 시스템의 SDL2를 앞에 둡니다.

```bash
LD_LIBRARY_PATH=/usr/lib/x86_64-linux-gnu BANANA_AIR_HOME=~/air /tmp/banana-air-build/x86_64/app/bin/banana-air --mock
```

창에서는 방향키, `A` `B` `X` `Y` `L` `R`, `Tab`(SELECT), `S`(START)를 쓰고 아래 창은 마우스로 누를 수 있습니다. `--mock`을 빼면 실제 재생기를 씁니다. `--mock`에서는 주소에 `denied`, `network`, `silent` 같은 낱말이 있으면 그 상황을 흉내 냅니다.

## 시험

화면을 고친 뒤에는 한 번에 확인하는 명령이 있습니다. 빌드하고 `core-test`, `text-test`, `input_test.py`를 돌린 다음 다섯 테마의 화면을 찍어 `out/ui/<테마>/<언어>/`에 PNG로 남깁니다. 세 언어를 모두 보려면 `ko` 대신 `all`을 쓰고, 테마 하나만 보려면 뒤에 `night`, `dial`, `wave`, `black`, `white` 가운데 하나를 붙입니다.

```bash
bash scripts/ui-check.sh ko
```

따로 돌릴 때는 다음과 같습니다.

```bash
python3 tests/make_media.py ffmpeg /tmp/banana-air-build/media    # libx264, libx265, libmp3lame이 든 ffmpeg
python3 tests/stream_test.py /tmp/banana-air-build/x86_64/app/bin/banana-air /tmp/banana-air-build/media
python3 tests/soak.py        /tmp/banana-air-build/x86_64/app/bin/banana-air /tmp/banana-air-build/media 30
python3 tests/input_test.py  /tmp/banana-air-build/x86_64/app/bin/banana-air
python3 tests/phone_test.py  /tmp/banana-air-build/x86_64/app/bin/banana-air
tests/ui-shots.sh            /tmp/banana-air-build/x86_64/app/bin/banana-air /tmp/banana-air-build/shots
```

| 시험 | 보는 것 |
| --- | --- |
| `core-test` | 목록 읽기, 탭과 커서, 즐겨찾기, 재시도 규칙, 저장, 주소로 받은 목록, 채널 1만 개에서 버튼 하나에 걸리는 시간 |
| `text-test` | 세 언어의 문구가 두 해상도에서 제자리에 들어가는지, 글꼴에 없는 글자가 있는지, 테마마다 글자와 바탕의 명암비가 충분한지 |
| `stream_test.py` | 로컬 HTTP·HTTPS 서버로 실제 재생, 빠른 전환, 장애, 인증서 거부, 채널 목록 받기(`list_`로 시작하는 것) |
| `soak.py` | TV와 라디오를 오래 재생하며 메모리와 끊김 |
| `input_test.py` | 버튼만으로, 터치만으로, 행 모서리 터치. 두 해상도. 실패한 것만 네 배 느리게 다시 해서 바쁜 PC 때문인지 가림 |
| `phone_test.py` | 채널 추가 화면을 연 프로그램에 HTTP로 접속해 추가, 틀린 번호, 깨진 요청, 느린 접속, 목록 주소, 닫은 뒤의 거부. 8090번부터의 포트를 씀 |
| `install_test.sh` | 설치 ZIP을 풀어 실행 스크립트로 실행, 덮어쓰기, 종료, 지우기. qemu 필요 |
| `ui-shots.sh` | 다섯 테마, 세 언어, 두 해상도로 주요 화면을 그림으로 저장. `BA_THEMES=wave BA_LANGS=zh`처럼 일부만 고를 수 있음 |

`-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined"`로 빌드한 파일도 같은 스크립트로 시험할 수 있습니다. 느린 환경에서는 `BA_SLOW=2`, 함께 돌릴 개수는 `BA_JOBS`로 정합니다.

## 구조

| 폴더 | 내용 |
| --- | --- |
| `src/core` | 목록, 상태 저장, 화면 전환과 재생 규칙, 휴대폰 페이지. SDL과 FFmpeg, 소켓을 쓰지 않음 |
| `src/player` | FFmpeg 재생기와 모의 재생기 |
| `src/ui` | 글꼴과 두 화면 그리기. 무엇을 어디에 그릴지는 `views.cpp`, 테마마다 다른 색과 모양은 `theme_*.cpp` |
| `src/platform` | 패널, 버튼, 터치, 덮개, 백라이트, 저장 위치, 휴대폰의 접속. 기기별 차이는 여기에만 둠 |
| `src/third_party` | QR 코드 생성기 1.8.0(Project Nayuki, MIT). BananaOS 소스에 든 것과 같은 파일이고 고치지 않음 |

## 테마

심야 항로(`night`, 기본), 다방 주파수(`dial`), 파도 클럽(`wave`), 검정(`black`), 흰색(`white`)이 있고, 고른 테마는 `state.json`의 `settings.theme`에 저장합니다. 고치거나 더하는 방법은 [UI-REDESIGN.md](UI-REDESIGN.md#테마의-구조)에 있습니다. 앞의 세 테마의 라디오 그림은 `tools/radio/`의 코드로 그리며, 고친 뒤 `python3 tools/radio_art.py`로 다시 만듭니다. 검정과 흰색의 라디오 그림과 기호(`assets/modern.png`)는 `python design/modern/art.py`로 만들고, 이때만 NumPy와 Pillow가 필요합니다.

## 배너

`docs/banner`의 그림은 [`tools/make_banner.py`](../tools/make_banner.py)가 그립니다. 모양이나 글을 고친 뒤 다시 실행합니다. 파이썬 기본 라이브러리만 씁니다.

```text
python3 tools/make_banner.py
```

- `banner.png`, `banner.svg`: 안내(README)의 머리. PNG는 줄여도 또렷하도록 2560×640으로 씁니다.
- `social.png`: 저장소 링크를 공유할 때 보이는 그림(1280×640). GitHub에서는 저장소 설정의 Social preview에 직접 올려야 합니다.

## 문구와 언어

화면의 글은 모두 [`src/core/strings.inc`](../src/core/strings.inc) 한 표에 있습니다. 한 줄에 영어, 중국어 간체, 한국어를 나란히 적고, 함께 적은 글꼴과 너비로 `text-test`가 넘치는 문구를 찾습니다. 기본은 영어이고 고른 언어는 `state.json`의 `settings.language`(`en`, `zh`, `ko`)에 저장합니다.

- 문구를 고치면 `core-test`와 `text-test`를 돌립니다. `{0}`, `{1}`은 세 언어에 모두 있어야 합니다.
- 언어를 더하려면 `strings.h`의 `Lang`과 `LangCount`, `strings.cpp`의 저장용 이름과 언어 이름, 표의 열을 늘립니다. 다른 글자가 필요하면 `Fonts`에 글꼴도 더합니다.
- 한자가 든 중국어 문구와, 갈무리에 없는 한자가 든 채널 이름은 글 전체를 Fusion Pixel로 그립니다. 한 줄 안에서 두 글꼴을 섞지 않습니다. 검정과 흰색 테마는 모든 글을 Noto Sans CJK KR로 그립니다. 중국어 화면에서는 한자를 같은 파일에 든 간체 자형으로 바꾸고, 이 글꼴에 없는 글자(`ł`, `ї` 등)만 픽셀 글꼴에서 빌립니다.
- 그룹이나 이름이 없는 채널의 표시(`Other`, `TV 01`)는 저장하지 않고 그릴 때 만듭니다.

## 휴대폰 페이지

`src/platform/phone_server.cpp`가 접속을 받고, `src/core/http.cpp`가 요청을 읽고, `src/core/phone.cpp`가 페이지를 만들어 `App`의 동작을 부릅니다. 메인 루프에서 기다리지 않는 소켓으로 돌아 스레드가 없습니다.

- QR 코드가 나와 있는 동안만 8090번(쓰고 있으면 8099번까지, 모두 쓰고 있으면 빈 포트 아무 곳)에서 듣습니다. 화면을 닫거나 절전에 들어가거나 종료하면 소켓을 모두 닫습니다.
- 주소의 첫 부분은 열 때마다 새로 만드는 8자 번호입니다. 틀리면 404만 보냅니다.
- 요청은 머리말 16KB, 본문 4MB, 연결 8개까지 받습니다. 페이지에는 스크립트가 없고 응답 머리말로도 막습니다.
- 페이지의 문구는 `strings.inc`에 너비 0으로 적습니다.
- 추가한 채널은 `phone-tv.m3u`와 `phone-radio.m3u`에만 씁니다. 파일 하나는 5MB까지 커지고, 넘게 되는 추가는 받지 않습니다. 같은 ID가 `tv.m3u`나 `radio.m3u`에도 있으면 사용자 파일의 것을 씁니다.

## FFmpeg에서 바꾼 것

`build-deps.sh`가 다섯 가지를 고칩니다. ZIP의 `licenses`에 차이(`FFmpeg-changes.patch`)와 빌드 스크립트(`FFmpeg-build.sh`)가 들어갑니다.

- 인증서 검증을 기본으로 켭니다. 원래 기본값은 끔입니다.
- 주소가 IP인 HTTPS 서버도 인증서의 이름을 대조합니다.
- 리디렉션이 `http`, `https`가 아니면 따라가지 않습니다.
- 나누어 보내는(chunked) 응답이 도중에 끊기면 오류로 알립니다. 원래는 끝까지 받은 것과 구별되지 않아, 반쪽 목록이 전의 목록을 덮어쓸 수 있습니다. 길이를 알려 주지 않고 연결을 닫아 끝내는 응답은 정상으로 끝냅니다.
- zlib을 켜서 gzip으로 온 응답을 풉니다. 앱은 압축을 부탁하지 않지만, 부탁하지 않아도 재생목록을 압축해 보내는 서버가 있습니다. FFmpeg의 압축 풀기는 깨진 응답에서 헛돌고 끊긴 응답을 다 받은 것으로 알아서, 둘 다 오류로 끝내게 고칩니다. 압축된 길이를 원래 길이로 알려 주는 것과, 여는 데 실패할 때마다 메모리가 조금씩 새는 것도 고칩니다. MP4와 ID3 안의 압축된 머리는 zlib을 켜기 전처럼 받지 않습니다. zlib은 넣지 않고 BananaOS에 있는 `libz.so.1`을 씁니다.
