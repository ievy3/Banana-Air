# Test results for Banana Air 0.1.2

Checked between 23 and 26 December 2026. "Not checked" means exactly that: nobody has seen it work yet.

**In short:** both screens, buttons, touch, a few real TV and radio streams, country lists, fill screen and quitting have been checked on an RG DS and an RG DS Plus with BananaOS 0.8.1. **How anything sounds has not been checked by ear**, because the handhelds were operated over the network at volume 0. Headphones, Bluetooth, a real phone, the lid, battery use and long playback on a handheld are also still open.

Test builds were numbered 0.0.1 to 0.0.18. 0.1.0 was the first public release and the same program as 0.0.18. 0.1.1 adds updating from inside the app. 0.1.2 adds Free-TV's lists and shows a channel once when several lists have it.

## Where it was checked

| Name | Setup | What it can tell |
| --- | --- | --- |
| PC | WSL Ubuntu 24.04, x86_64, with SDL's drivers for tests without a screen or sound card | What is drawn, input, playback rules, network handling |
| ARM64 | The program for the handhelds, run with qemu 8.2.2, glibc 2.41 from a BananaOS build | That the shipped files run and play. Says nothing about speed |
| RG DS | BananaOS 0.8.1. Test versions 0.0.16 to 0.0.18 | Screens captured over SSH, buttons and touch sent as input events. During one run someone also pressed the real buttons, and those plays are included |
| RG DS Plus | BananaOS 0.8.1. Test versions 0.0.3 to 0.0.16, 0.1.0 and 0.1.1 | The same. The screens were captured, not looked at, and the buttons were not pressed by hand |

All automatic tests use test signals from a local server. The streams on the handhelds were real ones.

## Checklist

| Item | PC | Handhelds |
| --- | --- | --- |
| Empty card, only TV, only radio | Passed | RG DS Plus: the empty card's screen, and reloading after adding a list |
| Korean names, commas, duplicate IDs and broken addresses in a list | Passed. Line numbers, reasons and counts are shown | RG DS Plus: names, duplicates and the number of errors |
| Tabs, groups, stars and scrolling while something plays | Passed. The channel only changes with A or a tap on a name | Both: TV goes on while browsing the radio tab. Groups, stars and scrolling: not checked |
| Switching between TV and radio ten times quickly | Passed. The recorded sound never has two channels at once | Not checked |
| A dropped connection, another channel or cancel during a retry | Passed, by stopping the server. Wi-Fi itself was not switched off | Not checked |
| Restart after the list's order changed | Passed. Restored by ID, and nothing plays by itself | RG DS: the list and last channel are restored and nothing plays by itself. A changed order: not checked |
| Long names, 16:9 video, taps on the corners of rows | Passed in 640×480 and 1024×768 | RG DS: tabs, stars, names and player buttons react where they are touched. Long names and a real finger: not checked |
| Start to quit with buttons only, and with touch only | Passed in both resolutions | Buttons: both. Touch: menus, settings, player and quitting on the RG DS Plus, starting a channel on the RG DS |
| Lid, stop, and BananaOS's menu after quitting | Partly: nothing plays by itself after the sleep signal | Both: quitting returns to the menu within 0.4 seconds with exit code 0. The lid: not checked |
| 30 minutes of TV and 30 minutes of radio | Passed with 0.0.1. No dropouts, memory did not grow | Not checked |

## Features

### Updates (0.1.1)

| Item | PC | Handhelds |
| --- | --- | --- |
| Checking for a new version | Passed, also against GitHub itself | RG DS Plus: asked GitHub 7 seconds after the start and showed that 0.1.0 is the newest. RG DS: not checked |
| Downloading | Passed. Resumes after dropped connections. Version 0.1.0 was downloaded from GitHub and its SHA-256 matched | RG DS Plus: a build that called itself 0.0.9 downloaded 0.1.0 from GitHub over Wi-Fi in a few seconds while a traffic camera went on playing. RG DS: not checked |
| Restarting with the new version | Passed. Every file is the new one, files that are gone are removed, and channels and settings are unchanged | RG DS Plus: 0.1.1 replaced itself with a test version 0.1.2 served on the device and started again. All 55 files matched the new ZIP, leftover files were gone, and channels and settings were unchanged. RG DS: not checked |
| Refusals | Passed: a damaged file, a full card, no release, only an older release, GitHub refusing. Nothing of the installed app changes | Not checked |
| Power cut while files are put in place | Passed. Killed at random moments in 40 rounds; the next start always finished the job, and `launch.sh` was always whole | Not checked by pulling the power |
| Another version copied to the card by hand in the meantime | Passed. That one stays | Not checked |

### Languages and themes

| Item | PC | Handhelds |
| --- | --- | --- |
| Three languages | Passed. Every text fits its place in both resolutions and no glyph is missing. Switching does not interrupt playback and is kept after a restart | RG DS Plus: English. Both: the list of countries in Korean. Switching: not checked |
| Five themes | Passed. The main screens were captured in all themes, languages and resolutions (1,800 pictures with 0.0.18) and samples of each looked at | RG DS Plus: all five, switched with the buttons |
| Contrast | Passed. At least 4.5:1 for text and 3:1 for buttons that can't be pressed, also over black and white video | - |

An AI translated the English and Chinese texts and a different AI reviewed them. No native speaker has checked them. The Chinese pixel font has all 3,755 common characters of GB2312 level 1 and 6,635 of all 6,763; missing ones appear as □. Black and White borrow letters such as `ł`, `ї` and `ğ` from the pixel font, so those look different.

### Sound and volume

| Item | PC | Handhelds |
| --- | --- | --- |
| Menu sounds | Passed. One sound per press, none while a channel is on, none when set to Off | RG DS Plus: the sound device opens 0.01 seconds after a press and closes 20 seconds after the last sound. Not heard |
| Switching to headphones or Bluetooth | Partly: imitated by changing BananaOS's sound settings file | Not checked |
| Volume on the top screen | Passed, for the app's volume and the handheld's buttons | RG DS Plus: both, with input events |

### Fill screen

| Item | PC | Handhelds |
| --- | --- | --- |
| Shape of the picture | Passed. Measured in pixels: the shape stays and an eighth is cut on each side of 16:9 | Both: a 16:9 stream fills the top screen in its own shape |
| ↑ and touch, kept after changing channels and restarting | Passed | Both. After a restart: RG DS only |
| 4:3 and radio | Passed. Nothing changes for 4:3, and radio has no button | Both |
| Load | - | RG DS: 101 % of one CPU core normally, 105 % filled. RG DS Plus: 97 % and 95 %, 52 °C. Both show 30 pictures a second and use 90 MB |

### Search, sleep timer and credits

| Item | PC | Handhelds |
| --- | --- | --- |
| Search | Passed: Korean first consonants, Latin letters, digits and pinyin initials, with buttons and touch, while something plays | RG DS Plus: typing and choosing with buttons and touch. While something plays: not checked |
| Sleep timer | Passed, including three real 15-minute waits | RG DS Plus: choosing a time and the display of the time left. Running out: not checked |
| Credits | Passed. The names, versions and licenses are compared with `licenses/NOTICE.txt` by a test | RG DS Plus |

### Adding channels from a phone

No real phone has been used yet. The page was opened in a PC browser at phone widths (320 and 375 px).

| Item | PC | Handhelds |
| --- | --- | --- |
| QR code | Passed. A decoder reads the right address in both resolutions | RG DS Plus: read from a captured screen by a decoder, and the page opened on a PC in the same Wi-Fi. A phone's camera: not checked |
| Adding a channel, a file or pasted text | Passed, also with 9,000 channels | RG DS Plus: one address without `https://`, from a PC |
| The user's own `tv.m3u` and `radio.m3u` | Passed. Never changed | Not checked |
| Channels that are already there | Passed. Named, and not added twice | Not checked |
| Deleting | Passed | RG DS Plus: one by one, on the device and from a PC. Delete all: not checked |
| Closing the window | Passed. Connections are refused, and the code is new the next time | RG DS Plus |
| Wrong codes, broken requests, files over 4 MB, 30 silent connections | Passed. Refused, and the app stays usable | Not checked |

### Channel lists by address

| Item | PC | Handhelds |
| --- | --- | --- |
| iptv-org, all countries (2.6 MB) | Passed. 11,437 of 11,451 channels; the other 14 have `rtmp` or `srt` addresses. 31 MB of memory | RG DS Plus: loaded in 1.3 seconds, 47 MB |
| iptv-org, one country | Passed | Both: South Korea, 70 channels |
| Free-TV, all countries (0.1.2) | Passed. 2,017 channels; pages of video sites, other kinds of addresses and repeated IDs are left out | Not checked |
| Free-TV, one country (0.1.2) | Passed. South Korea, 18 channels | Not checked |
| The same channel on two lists (0.1.2) | Passed with the real lists: 72 and 18 channels for South Korea show as 80, and the lists of all countries, 11,468 and 2,017, as 12,294. Favorites move along when a list is deleted | Not checked |
| The other list's address when the first doesn't open (0.1.2) | Passed with the local server: after a "not found" answer it played within 0.1 seconds. With real channels: not checked | Not checked |
| Radio Browser, one country | Passed. 102 stations for South Korea, 12,551 for the United States in 9 to 10 seconds | RG DS Plus: South Korea and Japan. RG DS: South Korea |
| Refreshing and deleting lists | Passed. Favorites and the position in the list are kept | Not checked |
| Refusals | Passed: 403, a wrong certificate, a redirect to `file://`, more than 12 MB, and responses that break off. The old list stays | Not checked |

Of the 102 South Korean stations listed by Radio Browser on 24 December 2026, 84 started playing on the PC. Twelve refused access (the addresses of six KBS stations had expired), two did not exist, two could not be reached, one took too long and one had a certificate problem. Of the TV channels listed by iptv-org, only BBS TV and BTN TV were played, on the RG DS.

With 11,508 channels on the PC, opening the group window takes 4 to 17 ms, search 6 to 38 ms and a restart 60 to 70 ms.

## Stream formats

First picture or sound on the PC comes from a local server, so real streams take longer. On the handhelds each stream was real and ran for about 20 seconds at volume 0.

| Format | PC | ARM64 | Handhelds |
| --- | --- | --- | --- |
| TV: HLS, H.264, 320×240 (a traffic camera) | Passed, 2 s | - | RG DS Plus: 1.4 s, 35 % of one CPU core. RG DS: 1.1 s, 32 %, 47 MB |
| TV: HLS, H.264/AAC, 640×360, 30 fps | Passed, 0.3 to 0.9 s | - | Not checked |
| TV: HLS, H.264/AAC, 1280×720, 30 fps | Passed, 0.2 s | - | RG DS Plus: 1.5 to 3.8 s, 95 to 105 %. RG DS: 1.8 to 1.9 s, 102 to 111 %, 93 to 117 MB |
| TV: HLS with AES-128 | Passed | - | Not checked |
| TV: HLS, H.265/AAC, 640×360 | Passed | - | Not checked |
| TV: MPEG-TS over HTTP | Passed | Passed | Not checked |
| Radio: MP3, 128 kbps, with song titles | Passed, 0.1 to 0.5 s | Passed | RG DS Plus: 3.0 to 3.8 s, 25 %. RG DS: 2.7 to 3.1 s, 18 to 19 % |
| Radio: AAC (ADTS), 96 kbps | Passed | Passed | Not checked |
| Radio: HLS with sound only, PLS playlists | Passed | - | Not checked |

- With several qualities, the best one up to 720p is chosen and 1080p is not loaded.
- Sound and picture were 6 to 7 ms apart on the PC. This was not measured on the handhelds.
- The RG DS showed 30 pictures a second in three measurements of 8 seconds, with at most 41 ms between two pictures. The RG DS Plus showed the same with at most 39 ms.

## Failures and security

| Situation | Result |
| --- | --- |
| A server that doesn't answer | Gives up after 12 seconds, tries again after 2 and 5 seconds, then says so |
| A stream that breaks off or silently stops | Reconnects. A silent stop counts after 10 seconds |
| 403, 404, or a web page instead of a stream | Not retried. The reason is shown |
| Certificates with another name, an unknown issuer or a past date, also for IP addresses, redirects and HLS parts | Refused before anything is requested |
| Redirects or HLS parts that lead to `file://` or `ftp://` | Refused |
| gzip without being asked | Read. Broken or cut-off data ends in an error, and half a list is never saved |
| Quitting while connecting | Ends within about 0.1 seconds, and the state is saved |
| The log and the state file | Contain no stream addresses |

## Automatic tests

| Test | Result |
| --- | --- |
| `core-test` | 10,070 checks, 0 failed. The same on ARM64 |
| `text-test` | 3,691 texts and glyphs, 285 contrasts, 38 checks of the smooth font, 8 credits, 0 failed. The same on ARM64 |
| `stream_test.py` | 65 tests, 0 failed. On ARM64, `list_play` and the seven gzip tests: 0 failed |
| `input_test.py` | 24 tests, 0 failed |
| `phone_test.py` | 8 tests, 0 failed |
| `update_test.py` | 10 tests, 0 failed. Four deliberate mistakes in the scripts were all caught |
| `install_test.sh` (ARM64) | 13 checks, 0 failed |
| ASan and UBSan (0.0.3) | 0 errors in `core-test`, `text-test`, and selected input, phone and playback tests |
| TSan, ASan and UBSan for the sound device (0.0.7) | 0 warnings while several threads called it at random for 12 seconds |

Tests that measure time sometimes fail on a busy PC and pass when repeated on their own.

## Notes from the handhelds

- **Screens:** the top one is `DSI-2` and the bottom one `DSI-1` on both. If they are ever swapped, set `BANANA_AIR_TOP_DISPLAY` to `1` or `0`.
- **Idle:** 6 to 7 % of one CPU core and 30 MB on the RG DS.
- **Temperature:** 41 °C with a traffic camera and 44 to 55 °C with a 720p stream on the RG DS, each for about a minute.
- **Screen off:** the backlights go off, and any button turns them on again.
- **An interrupt storm, once:** on one of nine starts of 0.0.3 on the RG DS Plus, the display controller raised more than 150,000 interrupts a second until BananaOS's menu reset both panels after quitting. The picture looked normal. Another app has had it on the same handheld once. It has not happened again since.
- **The clock** follows BananaOS's time zone.

## Still to be checked by a person

1. Radio and menu sounds from the speaker, headphones and Bluetooth, and whether the menu sounds have a good volume.
2. The QR code with the camera of an iPhone and an Android phone.
3. TV and radio for 30 minutes each, with temperature and battery.
4. Closing and opening the lid: playback should stay stopped.
5. The sleep timer running out.
6. Whether Chinese text looks right to someone who reads it.
