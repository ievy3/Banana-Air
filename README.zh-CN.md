<p align="center"><a href="README.md">English</a> · <a href="README.ko.md">한국어</a> · <strong>简体中文</strong></p>

<h1 align="center"><img src="docs/banner/banner.svg" width="100%" alt="Banana Air，BananaOS 上的电视和电台"></h1>

<p align="center">
  <a href="https://github.com/ievy3/Banana-Air/releases/latest"><img src="https://img.shields.io/github/v/release/ievy3/Banana-Air?label=release&amp;labelColor=1f3b47&amp;color=ffce5f" alt="最新版本"></a>
  <a href="https://github.com/ievy3/Banana-Air/releases"><img src="https://img.shields.io/github/downloads/ievy3/Banana-Air/total?label=downloads&amp;labelColor=1f3b47&amp;color=ffce5f" alt="GitHub 下载次数"></a>
  <a href="https://github.com/Bananalinux/BananaLinux"><img src="https://img.shields.io/badge/BananaOS-tested%20on%200.8.1-ffce5f?labelColor=1f3b47" alt="在 BananaOS 0.8.1 上测试"></a>
  <a href="#测试过的设备"><img src="https://img.shields.io/badge/for-RG%20DS%20%C2%B7%20RG%20DS%20Plus-ffce5f?labelColor=1f3b47" alt="适用于 RG DS 和 RG DS Plus"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-ffce5f?labelColor=1f3b47" alt="许可证：MIT"></a>
</p>

<p align="center"><strong>在 RG DS 和 RG DS Plus 上看网络电视、听网络电台。</strong><br>一款 BananaOS 应用：上屏播放节目，下屏选择频道。</p>

<p align="center"><a href="https://github.com/ievy3/Banana-Air/releases/latest"><strong>下载</strong></a> · <a href="#安装">安装</a> · <a href="docs/guide.zh-CN.md">使用指南</a> · <a href="docs/BUILD.md">构建</a>（英文）</p>

<p align="center">
  <a href="docs/img/watch.zh-CN.png"><img src="docs/img/watch.zh-CN.png" width="48%" alt="看电视：上屏是画面，下屏是音量和按键"></a>
  <a href="docs/img/radio.zh-CN.png"><img src="docs/img/radio.zh-CN.png" width="48%" alt="听电台：上屏是像素画灯塔、电台名和歌曲名，下屏是音量和按键"></a>
</p>

<p align="center"><sub>看电视（左）和听电台（右）。图中的频道是虚构的，电视画面是应用自带的图画。</sub></p>

<details><summary>频道列表、选择国家/地区和五个主题</summary>

<p align="center">
  <a href="docs/img/browse.zh-CN.png"><img src="docs/img/browse.zh-CN.png" width="48%" alt="上屏播放电视时，下屏的频道列表"></a>
  <a href="docs/img/countries.zh-CN.png"><img src="docs/img/countries.zh-CN.png" width="48%" alt="选择国家/地区来获取电视列表"></a>
</p>
<p align="center"><a href="docs/img/themes.zh-CN.png"><img src="docs/img/themes.zh-CN.png" width="100%" alt="五个主题：深夜航线、咖啡馆电波、海浪俱乐部、黑色、白色"></a></p>
</details>

在下屏选择频道，节目就会在上屏播放。播放时可以继续浏览列表，在选择别的频道之前，节目不会改变。电视和电台共用同一套列表和按键，所有功能也都可以触摸操作。

**应用不自带任何频道。** 请自行添加，或获取某个国家/地区的公开列表。

## 0.1.2 新功能

按 **START → 设置**，可以看到四个分类，分别是**常规**、**显示**、**播放与声音**和**更新与鸣谢**。

- **电台画面**。在 **显示 → 电台画面** 中选择 **动态视效**、**图片** 或 **静态图片**。[projectM](https://github.com/projectM-visualizer/projectm) 让画面随音乐变化，24 个 MilkDrop 预设约每 25 秒自动切换一次。按 **↑** 切换到下一个预设，按 **↓** 进入或退出全屏。
- **无线音频**。在 **播放与声音 → 声音输出** 中连接蓝牙耳机或音箱。收听电台时，还可以选择同一 Wi-Fi 网络中的 **AirPlay 音箱**。播放时点按音量条上方的设备名称即可切换输出。AirPlay 仅支持电台，暂不支持需要输入配对码的接收设备。
- **BananaOS 强调色**。关闭 **显示 → 使用 BananaOS 强调色** 即可恢复主题原色。五个主题都会调整选中行的文字颜色以提高可读性。如果强调色与背景过于接近，应用会保留主题原色。
- **新增 Free-TV 列表**。打开 **START → 添加频道 → 各国电视 · Free-TV**，选择国家或地区。多个列表中的同一频道只显示一次。如果一个地址无法播放，应用会尝试该频道的其他可用地址。

感谢 [@KClough](https://github.com/KClough) 贡献动态视效、强调色和无线音频功能。查看 [0.1.2 发行说明](https://github.com/ievy3/Banana-Air/releases/tag/v0.1.2)。

## 功能

**观看和收听**

- **电视和电台合为一个应用。** 电视支持 HLS，电台支持 MP3 和 AAC。电台发送歌曲名时会一并显示。
- **铺满屏幕。** 宽屏节目可以铺满 4:3 屏幕，不留空白。画面比例不变，按 ↑ 可恢复原始大小。
- **自动重连。** 信号中断时最多自动重连两次，连不上时会说明原因。
- **关闭屏幕和睡眠定时**，适合躺着听。

**查找频道**

- **按国家/地区获取电视和电台列表**，来自 [iptv-org](https://github.com/iptv-org/iptv)、[Free-TV](https://github.com/Free-TV/IPTV) 和 [Radio Browser](https://www.radio-browser.info)。
- **用手机添加频道。** 扫描二维码，粘贴地址或上传 M3U 文件。手机上无需安装任何东西。
- **也可以自己把 M3U 文件放到 SD 卡上。** 应用不会改动这些文件。
- **边输入边搜索**，还支持拼音首字母和韩文首辅音。
- **收藏、最近播放和分组。**

**为掌机而做**

- **支持简体中文、英文和韩文。**
- **五个主题：** 三个像素画主题，以及简洁的黑色和白色。
- **在应用内更新。** 有新版本时会提示，选择后才会下载并安装。
- **独立的应用音量。** 菜单音效也有自己的音量，播放频道时不会响。

## 安装

需要装有 BananaOS 的 RG DS 或 RG DS Plus 和 Wi-Fi。首次安装 0.1.2 时，请在 SD 卡上预留约 60 MB 空间。在应用内更新时，请预留至少 120 MB。

1. 从[最新版本](https://github.com/ievy3/Banana-Air/releases/latest)下载文件名以 `-rgds.zip` 结尾的安装包。两款掌机使用同一个文件。
2. 解压到装有 BananaOS 的 SD 卡的根目录（有 `roms` 和 `banana` 文件夹的位置）。
3. 在 **Apps** 中打开 **Banana Air**，在首个画面按 A 添加频道。

应用最初显示英文。可在 **START → Settings → General → Language** 中改为简体中文。

**从 0.1.1 更新时**，打开 **START → 设置 → 更新与鸣谢 → 检查更新**，选择 **下载 0.1.2 → 立即重启应用**。如果使用 0.1.0 或 0.1.2 测试版，请将 ZIP 解压到原来的位置并覆盖文件。频道列表、收藏和设置会保留在 `banana/air` 中。[卸载方法](docs/guide.zh-CN.md#卸载)

## 按键

| 按键 | 列表 | 播放界面 |
| --- | --- | --- |
| ↑ ↓ | 移动一行 | 电视：↑ 铺满屏幕 / 原始大小。电台：↑ 换一个视效，↓ 视效占满上屏 |
| ← → | 移动 6 行 | 调节应用音量 |
| A | 播放选中的频道 | 停止、重新播放 |
| B | 询问是否退出 | 返回列表 |
| X | 收藏选中的频道 | 收藏当前频道 |
| Y | 选择分组 | 选择分组 |
| L / R | 切换标签页 | 上一台、下一台 |
| SELECT | 播放界面 | 列表 |
| START | 菜单 | 菜单 |

搜索、睡眠定时、手机页面和错误提示的含义，请看[使用指南](docs/guide.zh-CN.md)。

## 测试过的设备

| 掌机 | BananaOS | Banana Air | 已确认的内容 |
| --- | --- | --- | --- |
| RG DS | 0.8.1 | 截至测试版 0.0.18（与 0.1.0 程序相同）。尚未确认在应用内更新 | 两块屏幕、按键、触摸、几个真实的电视和电台频道、按国家/地区获取的电台列表、铺满屏幕、关闭屏幕、退出 |
| RG DS Plus | 0.8.1 | 0.1.0，更新功能为 0.1.1 | 两块屏幕、按键、触摸、几个真实的电视和电台频道、按国家/地区获取的列表、铺满屏幕、五个主题、手机页面、菜单音效、在应用内更新、退出 |
| RG DS Plus | 0.8.1 | 0.1.2 | 使用软件渲染播放电视，并在电台和电视之间切换 |

从 0.1.1 到 0.1.2 的应用内更新已在 QEMU 中使用正式发布的 ARM64 应用测试。安装后的 87 个文件均与发行版 ZIP 一致，重启后频道列表、收藏和设置均已保留。

掌机自动化测试每次只持续几分钟，音量设为 0。长时间运行 GPU 动态视效、通过蓝牙和 AirPlay 收听、用真实手机添加频道、耗电情况及合盖行为仍需进一步测试。详见[以往测试结果](docs/TEST-RESULTS.md)和 [0.1.2 测试说明](https://github.com/ievy3/Banana-Air/releases/tag/v0.1.2)（英文）。

遇到问题时，请写明掌机型号和 BananaOS 版本，[提交 issue](https://github.com/ievy3/Banana-Air/issues)。卡上的 `banana/air/log.txt` 也有帮助：其中只记录频道 ID，不含直播地址。

## 须知

- **公开列表并非由广播机构提供。** iptv-org、Free-TV 和 Radio Browser 收集的是用户找到的地址。有些频道无法播放，有些只能在当地打开，还有些不清楚是否得到广播机构许可。请只观看和收听允许使用的频道。
- **应用不会向这两个网站报告你看了或听了什么**，只会下载你选择的列表。
- **应用启动时会向 GitHub 查询是否有新版本。** 可以在设置中关闭；在你选择之前不会下载任何内容。
- **不支持需要 DRM 或登录的频道。**
- **画质最高选到 720p。** 频道提供多种画质时，会选择 720p 以内最好的一种。只提供 1080p 的频道可能会卡顿。如果服务器在 12 秒内没有传来首个画面，该频道就无法打开。
- **没有节目表，也不能录制。** 合上机盖或离开应用时，播放会停止。
- **手机页面没有加密**，只在屏幕显示二维码时可以打开。请在自己的 Wi-Fi 下使用。

## 许可证与鸣谢

[Noctil Patchworks (@ievy3)](https://github.com/ievy3) 开发的 Banana Air 原创代码采用 [MIT 许可证](LICENSE)。只要保留版权声明和许可声明，任何人都可以使用、修改和分发这些代码。

应用包含 FFmpeg（LGPL 3.0 或更高版本）、独立程序 cliairplay（GPL 3.0）、projectM（LGPL 2.1）、Mbed TLS（Apache 2.0）、二维码生成库（MIT）、Unicode CLDR 的国家/地区名称（Unicode License v3），以及 Galmuri、Fusion Pixel 和 Noto Sans CJK KR 字体（SIL Open Font License 1.1）。各项许可证详见[内含的库和字体](packaging/licenses/NOTICE.txt)。

**MilkDrop 预设**共 24 个，均保留原始文件，版权归各自的权利人所有。Banana Air 的 MIT 许可证和 projectM 的 LGPL 均不适用于这些预设。我们未能逐一确认各预设的再分发授权。来源和署名详见[预设声明](packaging/licenses/NOTICE.txt)。

权利人或其代理人可[通过 GitHub 议题申请移除预设或更正署名](https://github.com/ievy3/Banana-Air/issues/new)。请提供文件名、您与作品的关系及具体请求。议题公开可见，请勿填写个人信息。收到权利人的移除请求后，我们会立即移除相应的预设。
