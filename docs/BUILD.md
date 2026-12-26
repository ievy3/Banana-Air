# Building Banana Air

Banana Air builds on Ubuntu 24.04, or in WSL on Windows. The same scripts make the x86_64 build for testing on a PC and the aarch64 build for the handhelds.

## What you need

```bash
sudo apt install build-essential g++-aarch64-linux-gnu cmake ninja-build pkg-config python3 openssl \
  libfreetype-dev libfreetype-dev:arm64 zlib1g-dev zlib1g-dev:arm64 \
  patch libgles-dev libgles-dev:arm64 libegl-dev libegl-dev:arm64
```

The arm64 packages need `dpkg --add-architecture arm64` and the ports.ubuntu.com repository.

Download these sources into `.deps/dl`. `build-deps.sh` checks them against [their hashes](../scripts/deps.sha256).

| Source | Used for |
| --- | --- |
| [SDL2 2.32.10](https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz) | Headers, linking and tests on a PC. Not in the ZIP: the handhelds use BananaOS's own |
| [FFmpeg 7.1.3](https://ffmpeg.org/releases/ffmpeg-7.1.3.tar.xz) | The player. Shipped as shared libraries |
| [projectM 4.1.8](https://github.com/projectM-visualizer/projectm/releases/download/v4.1.8/libprojectM-4.1.8.tar.gz) | The radio visuals. Shipped as a shared library |
| [Mbed TLS 3.6.8](https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.8/mbedtls-3.6.8.tar.bz2) | HTTPS. Linked statically into FFmpeg |
| [Galmuri 2.40.4](https://github.com/quiple/galmuri/releases/download/v2.40.4/Galmuri-v2.40.4.zip) | The pixel font. The three files used are already in `assets/fonts` |
| [Fusion Pixel 2026.10.16](https://github.com/TakWolf/fusion-pixel-font), 12px proportional zh_hans | The Chinese pixel font. Already in `assets/fonts` |
| [Noto Sans CJK KR 2.004](https://github.com/notofonts/noto-cjk/releases/tag/Sans2.004) Medium | The font of the Black and White themes. Already in `assets/fonts` |

## The app and its ZIP

```bash
scripts/build-deps.sh aarch64
scripts/build-sender.sh       # the AirPlay sender. Needs git and libssl-dev:arm64
scripts/build.sh aarch64
scripts/package.sh            # dist/Banana-Air-v<version>-rgds.zip
```

Intermediate files go to `/tmp/banana-air-build`, because unpacking alone takes minutes on a Windows drive (`/mnt/...`). Set `BA_BUILD` to use another folder. The version number is in one place, the `VERSION` file.

## Running it on a PC

```bash
scripts/build-deps.sh x86_64
scripts/build.sh x86_64
/tmp/banana-air-build/x86_64/app/core-test
/tmp/banana-air-build/x86_64/app/text-test assets/fonts
BANANA_AIR_HOME=~/air /tmp/banana-air-build/x86_64/app/bin/banana-air --mock
```

The SDL2 built here only has drivers for tests without a screen. To see the two windows, put the system's SDL2 first:

```bash
LD_LIBRARY_PATH=/usr/lib/x86_64-linux-gnu BANANA_AIR_HOME=~/air /tmp/banana-air-build/x86_64/app/bin/banana-air --mock
```

The keys are the arrows, `A` `B` `X` `Y` `L` `R`, `Tab` for SELECT and `S` for START. The mouse works as touch in the bottom window. Without `--mock` the real player is used. With it, words such as `denied`, `network` or `silent` in an address imitate that failure.

## Tests

One command builds the app, runs `core-test`, `text-test` and `input_test.py`, and saves pictures of the main screens as PNG in `out/ui/<theme>/<language>/`. Use `all` instead of `ko` for all three languages, and add `night`, `dial`, `wave`, `black` or `white` for a single theme.

```bash
bash scripts/ui-check.sh ko
```

The tests can also be run one by one:

```bash
APP=/tmp/banana-air-build/x86_64/app/bin/banana-air
python3 tests/make_media.py ffmpeg /tmp/banana-air-build/media    # an ffmpeg with libx264, libx265 and libmp3lame
python3 tests/stream_test.py $APP /tmp/banana-air-build/media
python3 tests/soak.py        $APP /tmp/banana-air-build/media 30
python3 tests/input_test.py  $APP
python3 tests/phone_test.py  $APP
python3 tests/update_test.py $APP
tests/ui-shots.sh            $APP /tmp/banana-air-build/shots
```

| Test | What it looks at |
| --- | --- |
| `core-test` | Reading lists, tabs and cursor, favorites, retry rules, saving, lists loaded by address, updates, and how long one button takes with 10,000 channels |
| `text-test` | Whether every text fits its place in three languages and two resolutions, missing glyphs, and the contrast of each theme |
| `stream_test.py` | Real playback from a local HTTP and HTTPS server, fast switching, failures, rejected certificates, loading channel lists (names starting with `list_`) |
| `soak.py` | Memory and dropouts over a long time of TV and radio |
| `input_test.py` | Buttons only, touch only, and the corners of the rows, in both resolutions. A test that fails is repeated four times slower, to tell a busy PC from a real problem |
| `bluetooth_test.py` | Turning Bluetooth on, pairing and switching, against a stand-in for BananaOS's script, and that Bluetooth stays on after the app ends |
| `phone_test.py` | Adding channels over HTTP while the QR code is open: wrong codes, broken requests, slow connections, lists, and refusal once it is closed. Uses ports from 8090 |
| `update_test.py` | A made-up release server and a made-up card: checking, downloading, resuming after a dropped connection, damaged files, a full card, and power cuts while the new version is put in place |
| `install_test.sh` | Unpacks the ZIP and starts it with its own scripts: installing over an old version, quitting, removing. Needs qemu |
| `ui-shots.sh` | Pictures of the main screens in five themes, three languages and two resolutions. `BA_THEMES=wave BA_LANGS=zh` picks some of them |

A build made with `-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined"` can be tested with the same scripts. `BA_SLOW=2` allows more time on a slow machine and `BA_JOBS` sets how many tests run at once.

## Layout of the source

| Folder | Contents |
| --- | --- |
| `src/core` | Lists, saved state, screens, playback rules, the phone page and the update rules. Uses no SDL, FFmpeg or sockets |
| `src/player` | The FFmpeg player, downloads, and stand-ins for tests |
| `src/ui` | Fonts, the radio visuals and the drawing of both screens. `views.cpp` decides what goes where; each theme's colors and shapes are in `theme_*.cpp` |
| `src/platform` | Panels, buttons, touch, the lid, backlights, where files are kept, and the phone's connection. Differences between handhelds stay here |
| `src/third_party` | QR Code generator 1.8.0 (Project Nayuki, MIT), unchanged |
| `packaging/store` | The entry in BananaOS's Apps menu and the scripts that start and update the app |

## Themes

The themes are Night Voyage (`night`, the default), Coffeehouse Dial (`dial`), Wave Club (`wave`), Black (`black`) and White (`white`). The chosen one is saved as `settings.theme` in `state.json`.

A theme is one file that fills in `Theme` from `src/ui/theme.h`: it sets the colors of the background, text and cursor, calls `bareDefaults()` for the rest, and draws the cursor. Other shapes only need a function where they differ. Touch areas come from `src/core/layout.h` alone, so a theme cannot move them. `text-test` checks the contrast.

The cursor, and the main button of Black and White, follow BananaOS's accent color: `src/ui/accent.cpp` reads it at start from `/data/banana/settings.conf` (`BANANA_SETTINGS` for another file) and from the BananaOS theme in use. With the default yellow, or without that file, they keep the theme's own colors. Draw them with `accent` and `onAccent`, not `Pick` and `Ink`.

To add a theme:

1. `ThemeId`, `ThemeCount` and `themeName` in `src/core/state.h`, and `themeKey` in `src/core/state.cpp`
2. Its name in three languages in `src/core/strings.inc`
3. `src/ui/theme_<name>.cpp`, its declaration in `theme.h`, and `theme()` in `theme.cpp`
4. `assets/radio/<name>.png`: 320×160 for a pixel theme, 1024×512 for a smooth one
5. `THEMES` and the list of radio pictures in `CMakeLists.txt`
6. The theme names in `tests/ui-shots.sh` and `scripts/ui-check.sh`
7. The theme table in the three user guides

The radio pictures of the three pixel themes are drawn by the code in `tools/radio`: run `python3 tools/radio_art.py` after changing it. The radio pictures and symbols of Black and White come from `python3 tools/modern_art.py`, which needs NumPy and Pillow.

## Radio visuals

For local testing with an existing FFmpeg and SDL build, CMake can also use an isolated projectM installation. If the projectM library is missing from `.deps/<arch>/lib`, it looks under `~/.cache/banana-air/projectM-4.1.8/<arch>` for the projectM, EGL and GLES headers in `include` and libraries in `lib`. Release packaging still uses the regular dependency build.

`src/ui/visualizer.cpp` runs projectM in its own thread, with an OpenGL ES 3 context that shares textures with the top panel's SDL renderer. A slow preset or shader therefore never holds up the buttons or the sound. Without OpenGL ES 3, for example with SDL's software renderer in the tests, the picture of the theme is shown.

- The presets are in `assets/presets`. All of them draw a frame in 27 ms or less on an RG DS Plus, at 768×384. A preset that can't keep up is left after about a second of slow frames.
- `packaging/projectm-fbo.patch` lets projectM 4.1.8 draw into a texture, as 4.2 can.

## Banner

The pictures in `docs/banner` are drawn by [`tools/make_banner.py`](../tools/make_banner.py), which needs only Python's standard library.

- `banner.svg` and `banner.png` are the head of the README.
- `social.png` (1280×640) is shown when a link to the repository is shared. It has to be uploaded by hand in the repository's settings, under Social preview.

## Texts and languages

Every text on the screen is in one table, [`src/core/strings.inc`](../src/core/strings.inc): English, Simplified Chinese and Korean side by side, with the font and width that `text-test` checks. The default is English, and the chosen language is saved as `settings.language` (`en`, `zh`, `ko`) in `state.json`.

- Run `core-test` and `text-test` after changing a text. `{0}` and `{1}` must appear in all three languages.
- To add a language, extend `Lang` and `LangCount` in `strings.h`, the keys and names in `strings.cpp`, and the columns of the table. Other scripts also need a font in `Fonts`.
- A line with Chinese characters that Galmuri lacks is drawn in Fusion Pixel as a whole; two pixel fonts are never mixed in one line. Black and White draw everything in Noto Sans CJK KR, use its Simplified Chinese forms when the app is in Chinese, and borrow only missing letters such as `ł` or `ї` from the pixel font.
- Labels for channels without a group or name (`Other`, `TV 01`) are made while drawing and are not saved.

## The phone page

`src/platform/phone_server.cpp` accepts connections, `src/core/http.cpp` reads the requests, and `src/core/phone.cpp` builds the page and calls the app. It runs on non-blocking sockets in the main loop, without threads.

- It listens only while the QR code is on the screen, on port 8090, or up to 8099 if that is taken, or any free port after that. Closing the window, sleep and quitting close all sockets.
- The address starts with an eight-character code that is new each time. Anything else gets a 404.
- Limits: 16 KB of headers, 4 MB of body, 8 connections. The page has no scripts, and the response headers forbid them too.
- Its texts are in `strings.inc` with width 0.
- Channels are only written to `phone-tv.m3u` and `phone-radio.m3u`, up to 5 MB each. If the same ID is also in the user's `tv.m3u` or `radio.m3u`, the user's file wins.

## AirPlay

The radio can play on an AirPlay speaker. `src/player/mdns.cpp` finds the speakers, because BananaOS has no mDNS service, and `src/core/receiver.cpp` reads their answers. `src/player/airplay.cpp` starts [cliairplay](https://github.com/music-assistant/airplay-cli) and gives it the sound.

- cliairplay is a program of its own (GPL 3.0). The app talks to it only through its input, a FIFO for commands and its status lines. Without the file the app offers no choice of speaker.
- `scripts/build-sender.sh` downloads its source at fixed commits and builds it.
- `BANANA_AIR_SENDER` names another program to use, for tests.
- When the speaker is lost, the radio goes on from the handheld.

## Bluetooth

`src/player/bluetooth.cpp` runs BananaOS's `/usr/libexec/banana/bluetooth` from its own thread. BananaOS then makes the headphones the sound device of every program, and `speaker.cpp` opens the device again when that changes. The script runs in a session of its own with no open files of the app: BananaOS ends everything in the app's process group when the app closes, and Bluetooth must stay on. The picture waits for the delay that `bluealsa-cli` reports.

## Updates

The app asks GitHub for the latest release of this repository, a few seconds after it starts and when the user chooses to. Downloading and restarting only happen when the user chooses them.

- `src/player/updater.cpp` downloads the ZIP into `.update` in the app's folder, over HTTPS only, and compares it with the size and SHA-256 that GitHub gives for it. Then it is unpacked there. Nothing of the installed app has changed so far.
- At the next start, `launch.sh` runs the new version's own `put.sh`, which copies the files over the old ones and `VERSION` last. If the power goes in between, the download is still complete in `.update`, and the next start does it again.
- `launch.sh` is replaced by renaming, so it is never half written. Keep it small.
- `put.sh` never touches `banana/air`, where channels and settings are.
- For this to work, a release needs a tag such as `v0.1.2` and the file `Banana-Air-v0.1.2-rgds.zip`.
- `BANANA_AIR_UPDATE=http://127.0.0.1:8000/x` makes the app look for `latest` there instead of GitHub, for tests.

## Changes to FFmpeg

`build-deps.sh` changes FFmpeg in five ways. The ZIP's `licenses` folder contains the differences (`FFmpeg-changes.patch`) and the build script (`FFmpeg-build.sh`).

- Certificates are verified by default.
- The certificate's name is also checked when the address of an HTTPS server is an IP.
- A redirect to anything other than `http` or `https` is not followed.
- A chunked response that breaks off is reported as an error. Before, it could not be told from a complete one, and half a channel list could have replaced a whole one.
- zlib is on, so gzip responses can be read: some servers compress playlists without being asked. Broken and cut-off gzip data ends in an error instead of a loop or a silent end, the compressed length is no longer given as the real one, and a small leak on failed connections is fixed. Compressed headers inside MP4 and ID3 are still refused. zlib itself is not shipped: BananaOS has it.
