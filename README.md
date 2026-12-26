<p align="center"><strong>English</strong> · <a href="README.ko.md">한국어</a> · <a href="README.zh-CN.md">简体中文</a></p>

<h1 align="center"><img src="docs/banner/banner.svg" width="100%" alt="Banana Air, TV and radio for BananaOS"></h1>

<p align="center">
  <a href="https://github.com/ievy3/Banana-Air/releases/latest"><img src="https://img.shields.io/github/v/release/ievy3/Banana-Air?label=release&amp;labelColor=1f3b47&amp;color=ffce5f" alt="Latest release"></a>
  <a href="https://github.com/ievy3/Banana-Air/releases"><img src="https://img.shields.io/github/downloads/ievy3/Banana-Air/total?label=downloads&amp;labelColor=1f3b47&amp;color=ffce5f" alt="Downloads from GitHub"></a>
  <a href="https://github.com/Bananalinux/BananaLinux"><img src="https://img.shields.io/badge/BananaOS-tested%20on%200.8.1-ffce5f?labelColor=1f3b47" alt="Tested on BananaOS 0.8.1"></a>
  <a href="#tested-on"><img src="https://img.shields.io/badge/for-RG%20DS%20%C2%B7%20RG%20DS%20Plus-ffce5f?labelColor=1f3b47" alt="For the RG DS and the RG DS Plus"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-ffce5f?labelColor=1f3b47" alt="License: MIT"></a>
</p>

<p align="center"><strong>Internet TV and radio on your RG DS or RG DS Plus.</strong><br>An app for BananaOS: the broadcast on the top screen, your channels on the bottom one.</p>

<p align="center"><a href="https://github.com/ievy3/Banana-Air/releases/latest"><strong>Download</strong></a> · <a href="#install">Install</a> · <a href="docs/guide.md">User guide</a> · <a href="docs/BUILD.md">Build</a></p>

<p align="center">
  <a href="docs/img/watch.png"><img src="docs/img/watch.png" width="48%" alt="Watching TV: the picture on the top screen, the volume and the buttons on the bottom one"></a>
  <a href="docs/img/radio.png"><img src="docs/img/radio.png" width="48%" alt="Listening to the radio: a pixel-art lighthouse, the station and the song on the top screen, the volume and the buttons on the bottom one"></a>
</p>

<p align="center"><sub>Watching TV (left) and listening to the radio (right). The channels in the pictures are made up, and the TV picture is the app's own artwork.</sub></p>

<details><summary>The channel list, picking a country, and the five themes</summary>

<p align="center">
  <a href="docs/img/browse.png"><img src="docs/img/browse.png" width="48%" alt="The channel list on the bottom screen while TV plays on the top one"></a>
  <a href="docs/img/countries.png"><img src="docs/img/countries.png" width="48%" alt="Picking a country to load its TV list"></a>
</p>
<p align="center"><a href="docs/img/themes.png"><img src="docs/img/themes.png" width="100%" alt="The five themes: Night Voyage, Coffeehouse Dial, Wave Club, Black and White"></a></p>
</details>

Pick a channel on the bottom screen and it plays on the top one. You can keep looking through your channels while it plays: nothing changes until you choose another one. TV and radio share one list and the same buttons, and everything also works by touch.

**The app comes without any channels.** You add your own, or load a public list for a country.

## What it does

**Watching and listening**

- **TV and radio in one app.** It plays HLS streams for TV, and MP3 and AAC stations for radio, with the song title when the station sends one.
- **MilkDrop visuals for the radio**, drawn by [projectM](https://github.com/projectM-visualizer/projectm) and moving with the music. ↑ shows the next one and ↓ fills the whole top screen. If you prefer the picture of the theme, choose it in Settings.
- **Fill screen.** Wide TV can fill the 4:3 screen without bands. The picture keeps its shape, and ↑ switches back.
- **It reconnects by itself** when a stream drops, up to two times, and tells you why if it can't.
- **Screen off and a sleep timer** for listening in bed.

**Finding channels**

- **TV and radio lists by country**, from [iptv-org](https://github.com/iptv-org/iptv), [Free-TV](https://github.com/Free-TV/IPTV) and [Radio Browser](https://www.radio-browser.info). Pick a country and the list is downloaded. A channel that is on more than one list shows once.
- **Add channels from your phone.** Scan the QR code, then paste an address or upload an M3U file. Nothing to install on the phone.
- **Or copy M3U files to the SD card** yourself. The app never changes them.
- **Search as you type**, also by Korean first consonants and by pinyin initials.
- **Favorites, recent channels and groups.**

**Made for the handheld**

- **In English, Korean and Simplified Chinese.**
- **Five themes:** three in pixel art, and a plain black and a plain white one.
- **Updates from inside the app.** It tells you when there is a new version, and installs it when you say so.
- **Its own volume**, separate from the device's, and menu sounds with their own volume that stay silent while a channel is on.

## Install

You need an RG DS or RG DS Plus with BananaOS, Wi-Fi, and about 40 MB free on the card (100 MB to update from inside the app).

1. Download the ZIP from the [latest release](https://github.com/ievy3/Banana-Air/releases/latest).
2. Unzip it into the top folder of the SD card that holds BananaOS, the one with the `roms` and `banana` folders in it.
3. Open **Banana Air** from **Apps**, and press A on the first screen to add channels.

To update, open **START → Settings → Updates and credits** in the app. Version 0.1.0 can't do this yet: unzip the new version over it once. Your channels, favorites and settings are in `banana/air` and stay as they are. How to uninstall is in the [user guide](docs/guide.md#uninstalling).

## Buttons

| Button | Channel list | Player |
| --- | --- | --- |
| ↑ ↓ | Move one row | TV: ↑ fills the screen / original size. Radio: ↑ next visual, ↓ visuals on the whole screen |
| ← → | Move six rows | App volume |
| A | Play the selected channel | Stop, or start again |
| B | Quit (asks first) | Back to the list |
| X | Favorite the selected channel | Favorite the current channel |
| Y | Choose a group | Choose a group |
| L / R | Switch tabs | Previous / next channel |
| SELECT | Go to the player | Go to the list |
| START | Menu | Menu |

Search, the sleep timer, the phone page and what the error messages mean are explained in the [user guide](docs/guide.md).

## Tested on

| Handheld | BananaOS | Banana Air | What was checked |
| --- | --- | --- | --- |
| RG DS | 0.8.1 | up to test version 0.0.18, the same program as 0.1.0. Updating from inside the app is not checked | Both screens, buttons, touch, a few real TV and radio streams, a country's radio list, fill screen, screen off, quitting |
| RG DS Plus | 0.8.1 | 0.1.0, and updating in 0.1.1 | Both screens, buttons, touch, a few real TV and radio streams, country lists, fill screen, the five themes, the phone page, menu sounds, updating from inside the app, quitting |

This was done over the network by a script, at volume 0 and for a few minutes at a time. Some of it was checked in earlier test versions. **Still to be checked by a person:** the sound itself, headphones and Bluetooth, the phone page on a real phone, longer playback, battery use, and closing the lid. The full record is in the [test results](docs/TEST-RESULTS.md).

Something doesn't work? Please [open an issue](https://github.com/ievy3/Banana-Air/issues) with your handheld and BananaOS version. The file `banana/air/log.txt` on the card helps too: it names channels by their ID but contains no stream addresses.

## Good to know

- **The public lists are not from broadcasters.** iptv-org, Free-TV and Radio Browser collect addresses that their users found. Some channels don't play, some only open in their own country, and for some it isn't clear whether the broadcaster allows the address. Watch and listen only to what you are allowed to use.
- **What you play is not reported** to either of them. The app only downloads the list you choose.
- **When it starts, the app asks GitHub whether there is a new version.** You can turn that off in Settings. Nothing is downloaded until you choose it.
- **No DRM and no accounts.** Channels that need either won't play.
- **Up to 720p.** If a channel offers several qualities, the app picks the best one up to 720p. A channel that comes only in 1080p may stutter. If a server takes longer than 12 seconds to send a first picture, the channel doesn't open.
- **There is no TV guide and no recording**, and closing the lid or leaving the app stops the channel.
- **The phone page is not encrypted.** It works only while the QR code is on the screen. Use it on your own Wi-Fi.

## License and credits

[Noctil Patchworks (@ievy3)](https://github.com/ievy3) releases Banana Air's original code under the [MIT License](LICENSE). You may use, change and share the code as long as you keep the copyright and license notice.

It includes FFmpeg (LGPL 3.0 or later), cliairplay as a separate program (GPL 3.0), projectM (LGPL 2.1), Mbed TLS (Apache 2.0), a QR code generator (MIT), country names from Unicode CLDR (Unicode License v3), and the fonts Galmuri, Fusion Pixel and Noto Sans CJK KR (SIL Open Font License 1.1). See the [list of included software and fonts](packaging/licenses/NOTICE.txt).

**MilkDrop presets.** The 24 unmodified presets belong to their respective rights holders. Neither Banana Air's MIT license nor projectM's LGPL covers them. We could not verify redistribution permission for each file. See [preset sources and credits](packaging/licenses/NOTICE.txt).

Rights holders or their representatives can [request removal or a credit correction](https://github.com/ievy3/Banana-Air/issues/new). Include the filename, your connection to the work and the requested action. Issues are public, so omit personal information. We will promptly remove a preset at its rights holder's request.
