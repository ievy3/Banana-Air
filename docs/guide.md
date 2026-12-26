# Banana Air user guide

English · [简体中文](guide.zh-CN.md) · [한국어](guide.ko.md)

Banana Air plays internet TV and radio on BananaOS handhelds (RG DS and RG DS Plus). The broadcast appears on the top screen, and you pick channels on the bottom screen. The app's text is available in English, Simplified Chinese and Korean.

> **On an RG DS and an RG DS Plus, the screens, buttons, touch and playback of a few real streams have been checked. Changing themes and the phone page for adding channels were checked on the RG DS Plus only. The runs were short and done remotely at volume 0, so the sound itself and long playback have not been checked.** Details are in the [test results](TEST-RESULTS.md).

## Installation

1. Unzip the ZIP you downloaded (`Banana-Air-v…-rgds.zip`) into the top folder of the SD card that holds BananaOS (the folder with `roms` and `banana` in it). You should now see `Banana Air.sh` inside `store/tiles` and a `bananaair` folder inside `store/apps`.
2. Start **Banana Air** from **Apps** in BananaOS.
3. On the first screen, press A to add channels. You can send an address from your phone, or pick a country to load its TV or radio list. You can also copy channel files to the card yourself.

## Updating

Open **START → Settings → Updates and credits** and choose **Check for updates**. If there is a new version, choose **Download**, then **Restart now**. You can keep watching while it downloads. If you quit without restarting, the new version is installed the next time you start the app. Your channel files, favorites and settings are kept separately in `banana/air`, so they stay as they are.

- A few seconds after it starts, the app also asks GitHub whether there is a new version, and tells you in the channel list if there is. It never downloads one by itself. To stop asking, set **Check at startup** to Off in the same window.
- The download is about 20 MB, and the card needs about 100 MB free for it. It is checked before anything changes. If it is damaged or the connection fails, the version you have stays.
- If the power goes off while the new version is being installed, the next start finishes it.
- Version 0.1.0 can't update itself yet. Download the newest ZIP from [github.com/ievy3/Banana-Air](https://github.com/ievy3/Banana-Air/releases/latest) once and unzip it over the old version. This way of updating always works.

## Changing the language

To switch from English, open **START → Settings → Language** and press the → button once for 简体中文 (Simplified Chinese) or twice for 한국어 (Korean). The change takes effect right away and is remembered the next time you start the app. Channel names appear exactly as written in your lists, and song titles exactly as the station sends them.

## Changing the theme

Open **START → Settings → Theme** and choose one with ← and →. The change shows on both screens right away, does not interrupt playback, and is remembered the next time you start the app.

| Theme | Look |
| --- | --- |
| Night Voyage (default) | Deep navy background, a moonlight-yellow cursor with four corner marks, a lighthouse and moon on the radio screen |
| Coffeehouse Dial | Dark brown background, an apricot cursor with a bar at each end, an old radio and coffee on the radio screen |
| Wave Club | Deep sea-blue background, an aqua cursor with a chevron, a duck in headphones on the radio screen |
| Black | Black background, white selection bar, smooth type and a white waveform on the radio screen |
| White | White background, rounded black selection bar, smooth type and a mountain lake on the radio screen |

## Menu sounds

Moving the cursor or pressing a button plays a short sound. Open **START → Settings → Menu sounds** and use ← and → to choose Off, 20%, 40%, 60% (default), 80% or 100%. Each change plays a sound at the new volume. Menu sounds are silent while a TV or radio channel is on and come back when you stop it. Their volume is separate from the channel's. The Menu sounds setting in BananaOS only affects the BananaOS menu.

## Adding channels from your phone

1. On the device, open **START → Add channels → Use your phone**. A QR code appears.
2. With your phone on the same Wi-Fi, scan the QR code with its camera and open the link. You don't need to install anything on the phone.
3. On the page that opens, choose TV or Radio, then paste a stream address or upload an M3U file. If you enter the address of a channel list (.m3u), every channel in it is added.
4. Press B on the device to close the screen. The cursor will be on the channel you just added, so press A to play it.

- Added channels are saved in `phone-tv.m3u` and `phone-radio.m3u` in `banana/air`. Your own `tv.m3u` and `radio.m3u` are never changed.
- The page also lists the names of the channels already on the card. If you add one you already have, it tells you which one and does not add it twice.
- If the address of a channel you added from your phone changes, upload the new list with the same `tvg-id`. The address is replaced and the channel stays in your favorites. Channels in `tv.m3u` or `radio.m3u` are not changed this way, so edit those files yourself.
- To delete a channel you added, tap **Delete** under it on the phone page, then tap the **Delete** that appears next to **Cancel**. On the device, select the channel, open START → **Channel details** and press X.
- The page works only while the QR code is shown on the device, and the code in its address changes every time. The connection is not encrypted, so don't use it on public Wi-Fi.
- Enter the whole stream address, starting with `https://` or `http://`. If that part is missing, the page fills it in and shows the address again, so check it and tap the button once more.
- If the page doesn't open, check that the phone and the device are on the same Wi-Fi. Guest networks often block connections between devices.

## Add a whole channel list by address

If a list with many channels (.m3u) is on the internet, the app can download and save it. For [iptv-org](https://github.com/iptv-org/iptv) and [Free-TV](https://github.com/Free-TV/IPTV), public collections of TV lists, and [Radio Browser](https://www.radio-browser.info), a public collection of radio stations, you only pick a country.

- **Pick a country**: on the device, open **START → Add channels** and choose **TV by country** (iptv-org or Free-TV) or **Radio by country**. iptv-org has far more channels; Free-TV is a smaller list of free ones. You can use both. Choose a country with ↑ ↓ and press A to load its list. Radio lists start with the most played stations. L / R jumps to the next letter.
- **Enter an address**: put the address of the list in the address box of the phone page. Large lists work too, such as `https://iptv-org.github.io/iptv/index.m3u` with over 10,000 channels from every country. A large list takes a while to load, and you can keep watching or browsing meanwhile.
- **Channels on more than one list** show once, from the list you added first. The other address is kept: if the first one doesn't open, the app tries it by itself. Your own channels always stay.
- **Find channels**: press Y in the list to show one category or country. L / R jumps there as well. To find a channel by name, use **Search channels**.
- **Refresh or delete**: select the list under **START → Add channels**, or use the phone page. Lists are saved on the card, so they are not downloaded again at the next start. If more and more channels stop working, refresh the list. Favorites are remembered after you delete a list and come back when the same channel does.
- A list can be up to 12 MB, and you can keep up to 30 lists. Channels whose address isn't `http` or `https`, or is a page on YouTube, Twitch or Dailymotion, are left out, and the phone page shows how many.

iptv-org, Free-TV and Radio Browser are not broadcasters. They collect addresses found by their users. Some channels don't play or only open in their own country, and for some it isn't clear whether the broadcaster allows the address. The app does not contain these lists. It downloads one from there when you choose it. It never tells any of them what you watch or listen to. Watch only what you are allowed to use.

## Channel files

List TV channels in `banana/air/tv.m3u` and radio stations in `banana/air/radio.m3u`. You only need one of the two. No stream addresses are included, so add ones you are allowed to use.

```text
#EXTM3U
#EXTINF:-1 tvg-id="demo.tv" group-title="Lifestyle",Banana TV
https://example.invalid/live/index.m3u8
```

- Save the files as UTF-8. The address above only shows the format and does not play. You can find files in the same format in `store/apps/bananaair/samples`.
- If you set a `tvg-id`, the channel stays in your favorites even if you later change its address or the order of the list.
- Only `http` and `https` addresses work.
- If you change a file while the app is running, press START → **Reload lists**. If any lines could not be read, the app shows their line numbers and the reasons.

## Controls

| Button | Channels screen | Player screen |
| --- | --- | --- |
| ↑ ↓ | Move one row | TV: ↑ fills the screen / original size. Radio: ↑ next visual, ↓ visuals on the whole screen |
| ← → | Move six rows | Change the app volume |
| A | Play the selected channel | Stop, or Watch / Listen to start again |
| B | Quit (asks first). Cancels first if a channel is connecting | Cancel connecting, or go back to Channels |
| X | Favorite the selected channel | Favorite the current channel |
| Y | Choose a group | Choose a group |
| L / R | Switch tabs | Previous / next channel |
| SELECT | Go to Player | Go to Channels |
| START | Menu | Menu |

- Every button, tab, row and star on the bottom screen can also be tapped. Swipe up or down to scroll the list.
- The highlighted row is your cursor, and ▶ marks the channel that is playing. Browsing the list does not change the channel.
- The device's volume buttons and the app volume work separately. The app volume changes only the channel; the device volume changes both the channel and the menu sounds. Whichever you change, the top screen shows the new level for a moment.
- **Fill screen** shows wide TV, such as 16:9, on the top screen without the bands above and below. The picture keeps its shape, so the left and right sides are cut off: an eighth on each side for 16:9. If that cuts off subtitles, press ↑ again to go back to the original size. The size you choose stays when you change channels or restart the app. While the picture fills the screen, the clock and channel name show only for 3 seconds after you change channels. 4:3 channels always fill the screen.
- **Radio visuals** move with the music on the top screen. They change every 25 seconds, or when you press ↑. ↓ makes them take up the whole top screen and switches back; the clock and the station name then show only for 3 seconds after a station starts. For the theme's picture instead, open **START → Settings → Display → Radio screen** and choose **Picture**, or **Still picture** to stop the moving bars as well. To add your own visuals, copy MilkDrop presets (`.milk`) to `store/apps/bananaair/share/presets`. An update removes them, so keep your own copies. One that is too slow for the handheld is skipped after a few seconds.
- **Screen off** turns off only the bottom screen while TV is playing, and both screens otherwise. Press any button or touch the bottom screen to turn them back on; that press or touch does nothing else.
- Closing the lid stops playback. Open it again and press A on the Player screen to reconnect to the same channel.

## Finding a channel

Open **START → Search channels**. A keyboard appears on the bottom screen, and matching TV and radio channels appear as you type. Choosing one plays it right away. Whatever is playing keeps playing while you search.

- Any part of the name works. Leave out spaces and symbols: for `CCTV-1`, type `CCTV1`.
- For Korean names, type the first consonant of each syllable: `바나나` is `ㅂㄴㄴ`. For a doubled consonant, type the single one: `까치` is `ㄱㅊ`.
- For Chinese names, type the first letter of each syllable in pinyin: `新闻` is `XW`. All common simplified characters work, but only some rare and traditional ones do. A character with several readings is usually found under just one of them.
- The consonant keys appear only if your lists contain Korean names. Dimmed keys lead to no channel. Letters that are not on the keyboard, such as Japanese kana or Cyrillic, can't be typed.

| Button | On the keyboard | On the results |
| --- | --- | --- |
| Arrows | Choose a letter. ↑ from the top row goes to the results | ↑ ↓ one row, ← → one page. ↓ from the last row goes back to the keyboard |
| A | Type the letter | Play |
| X | Delete one letter | Delete one letter |
| START | Go to the results | Go to the keyboard |
| B | Close | Close |

You can also tap the keys, the results and the delete icon.

## Playing the radio on an AirPlay speaker

On the Player screen of a radio station, tap the button above the volume bar, or open **START → Settings → Playback and sound → Sound output**. Choose **AirPlay speaker**, then a speaker from the list. The radio moves there after a few seconds, and the choice is kept for the next time. Choose **This device's speaker** to bring it back.

- The handheld and the speaker must be on the same Wi-Fi.
- The app volume is the speaker's volume: 100% is as loud as the speaker goes.
- Only the radio is sent. TV and the menu sounds stay on the handheld.
- Devices marked **May need a code**, such as an Apple TV, may refuse: entering a code isn't supported yet.
- If the speaker can't be reached or drops out, the radio goes on from the handheld.

## Bluetooth headphones and speakers

Open **START → Settings → Playback and sound → Sound output** and choose **Bluetooth**. If Bluetooth is off, the app asks and turns it on. It then stays on until you turn it off in the BananaOS settings.

- Paired headphones and speakers come first. To pair a new one, put it in pairing mode and choose it when it appears. This can take up to a minute.
- Anything nearby may be in the list: what it is only shows after pairing. Names of low energy devices, such as a speaker's side for its phone app, are left out because they can't play music.
- While one is connected, choosing another asks before switching.
- To cancel while it is connecting, press A on it again.
- Radio, TV and the menu sounds all play there.
- The app volume is the device's own volume, and starts where it already is. The handheld's volume buttons change the same one.
- Pause on the device stops the station and play starts it again. The skip buttons change the station.
- **This device's speaker** disconnects it.

## Sleep timer

Open **START → Settings → Sleep timer** and use ← and → to choose 15, 30, 60, 90 or 120 minutes. When the time is up, the channel stops and both screens turn off. The time left is shown in Settings and next to the moon at the top of the top screen, and both screens let you know one minute before. While a 4:3 channel fills the top screen, look in Settings instead. Press any button or touch the bottom screen to turn the screens back on. Quitting the app or closing the lid cancels the timer.

The timer does not switch the device off.

## When a channel won't play

| Message | What it means |
| --- | --- |
| Couldn't connect to the stream · The stream isn't responding · The stream was interrupted · The stream ended or was cut off | There is a problem with your Wi-Fi or the broadcaster's server, or the server name in the address is wrong. The app tries to reconnect by itself up to two times, first after 2 seconds, then after 5 |
| Access to this stream was denied | The server blocked it. Trying again won't help |
| This format isn't supported | The app can't decode this format, or the stream is protected by DRM |
| Stream not found · The stream address isn't valid | Check the address of the channel. If you added it from your phone, delete it and add it again |
| Secure connection not verified | The server's certificate is not valid, or the date on your device is wrong |
| This is a channel list | The channel's address is the address of a list. The app downloads that list right away and adds its channels. If that fails, enter the address again under Add channels |
| Audio output isn't available | Check your headphones or Bluetooth connection |

The log is saved in `banana/air/log.txt`. It records the app and OS versions, the device name, channel IDs, playback states and error types, but never stream addresses. If the top and bottom screens are swapped, try adding `export BANANA_AIR_TOP_DISPLAY=1` below the second line of `Banana Air.sh`. If nothing changes, use `0` instead of `1`.

## Uninstalling

Delete these three items from the card:

- `store/tiles/Banana Air.sh`
- `store/apps/bananaair`
- `store/tiles/media/box/Banana Air.png`

To remove your channel files and favorites as well, delete `banana/air` too.

## Credits and license

Banana Air is made by [Noctil Patchworks (@ievy3)](https://github.com/ievy3). To see the app version and the libraries and fonts it includes, choose **START → Settings → Updates and credits → Credits**.

Banana Air's original code is available under the MIT License. Keep the copyright and license notice when sharing the code. The included libraries and fonts have their own licenses in the installed app's `licenses` folder.

**MilkDrop presets.** The 24 unmodified presets belong to their respective rights holders. Neither Banana Air's MIT license nor projectM's LGPL covers them. We could not verify redistribution permission for each file. See `licenses/NOTICE.txt` for sources and credits.

Rights holders or their representatives can [request removal or a credit correction](https://github.com/ievy3/Banana-Air/issues/new). Include the filename, your connection to the work and the requested action. Issues are public, so omit personal information. We will promptly remove a preset at its rights holder's request.
