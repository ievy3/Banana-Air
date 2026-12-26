<p align="center"><a href="README.md">English</a> · <strong>한국어</strong> · <a href="README.zh-CN.md">简体中文</a></p>

<h1 align="center"><img src="docs/banner/banner.svg" width="100%" alt="Banana Air, BananaOS용 TV와 라디오"></h1>

<p align="center">
  <a href="https://github.com/ievy3/Banana-Air/releases/latest"><img src="https://img.shields.io/github/v/release/ievy3/Banana-Air?label=release&amp;labelColor=1f3b47&amp;color=ffce5f" alt="최신 버전"></a>
  <a href="https://github.com/ievy3/Banana-Air/releases"><img src="https://img.shields.io/github/downloads/ievy3/Banana-Air/total?label=downloads&amp;labelColor=1f3b47&amp;color=ffce5f" alt="GitHub에서 내려받은 횟수"></a>
  <a href="https://github.com/Bananalinux/BananaLinux"><img src="https://img.shields.io/badge/BananaOS-tested%20on%200.8.1-ffce5f?labelColor=1f3b47" alt="BananaOS 0.8.1에서 시험"></a>
  <a href="#시험한-기기"><img src="https://img.shields.io/badge/for-RG%20DS%20%C2%B7%20RG%20DS%20Plus-ffce5f?labelColor=1f3b47" alt="RG DS와 RG DS Plus용"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-ffce5f?labelColor=1f3b47" alt="라이선스: MIT"></a>
</p>

<p align="center"><strong>RG DS와 RG DS Plus로 인터넷 TV와 라디오를 보고 듣습니다.</strong><br>BananaOS용 앱입니다. 위 화면에 방송이 나오고 아래 화면에서 채널을 고릅니다.</p>

<p align="center"><a href="https://github.com/ievy3/Banana-Air/releases/latest"><strong>내려받기</strong></a> · <a href="#설치">설치</a> · <a href="docs/guide.ko.md">사용 안내</a> · <a href="docs/BUILD.md">빌드</a>(영어)</p>

<p align="center">
  <a href="docs/img/watch.ko.png"><img src="docs/img/watch.ko.png" width="48%" alt="TV 보기: 위 화면에 영상, 아래 화면에 음량과 버튼"></a>
  <a href="docs/img/radio.ko.png"><img src="docs/img/radio.ko.png" width="48%" alt="라디오 듣기: 위 화면에 픽셀 등대 그림과 방송국, 곡명, 아래 화면에 음량과 버튼"></a>
</p>

<p align="center"><sub>TV 보기(왼쪽)와 라디오 듣기(오른쪽). 그림 속 채널은 지어낸 것이고, TV 화면은 앱에 든 그림입니다.</sub></p>

<details><summary>채널 목록, 나라 고르기, 다섯 테마</summary>

<p align="center">
  <a href="docs/img/browse.ko.png"><img src="docs/img/browse.ko.png" width="48%" alt="위 화면에 TV가 나오는 동안 아래 화면에서 보는 채널 목록"></a>
  <a href="docs/img/countries.ko.png"><img src="docs/img/countries.ko.png" width="48%" alt="TV 목록을 받을 나라 고르기"></a>
</p>
<p align="center"><a href="docs/img/themes.ko.png"><img src="docs/img/themes.ko.png" width="100%" alt="다섯 테마: 심야 항로, 다방 주파수, 파도 클럽, 검정, 흰색"></a></p>
</details>

아래 화면에서 채널을 고르면 위 화면에 나옵니다. 방송이 나오는 동안에도 목록을 둘러볼 수 있고, 다른 채널을 고르기 전까지 방송은 바뀌지 않습니다. TV와 라디오는 같은 목록과 같은 버튼을 쓰고, 모든 기능을 터치로도 쓸 수 있습니다.

**앱에 채널은 들어 있지 않습니다.** 직접 추가하거나, 나라별 공개 목록을 받아서 씁니다.

## 0.1.2에서 달라진 점

**START → 설정**을 열면 **일반**, **화면**, **재생 및 소리**, **업데이트와 크레딧** 네 항목이 나옵니다.

- **라디오 화면을 고를 수 있습니다.** **화면 → 라디오 화면**에서 **음악 시각화**, **그림**, **정지 그림** 중 하나를 고르세요. 음악 시각화는 [projectM](https://github.com/projectM-visualizer/projectm)이 음악에 맞춰 그리며, MilkDrop 프리셋 24개가 약 25초마다 바뀝니다. **↑**를 누르면 다음 프리셋으로 넘어가고 **↓**를 누르면 전체 화면을 켜거나 끕니다.
- **무선 이어폰과 스피커로 들을 수 있습니다.** **재생 및 소리 → 소리 출력**에서 블루투스 이어폰이나 스피커를 연결하세요. 라디오는 같은 Wi-Fi에 연결된 **AirPlay 스피커**로도 보낼 수 있습니다. 재생 중에는 음량 막대 위의 기기 이름을 눌러 출력을 바꿉니다. AirPlay는 라디오 전용이며 코드 입력이 필요한 수신기는 지원하지 않습니다.
- **BananaOS 강조색을 쓸 수 있습니다.** **화면 → BananaOS 강조색 적용**을 끄면 테마 고유의 색으로 돌아갑니다. 다섯 테마 모두 선택한 행의 글자색을 읽기 쉽게 조정하고, 강조색이 배경과 너무 비슷하면 테마색을 유지합니다.
- **Free-TV 목록을 추가했습니다.** **START → 채널 추가 → 나라별 TV · Free-TV**에서 나라를 고르세요. 여러 목록에 겹치는 채널은 한 번만 표시하고, 한 주소로 재생할 수 없으면 같은 채널의 다른 주소로 다시 시도합니다.

시각화와 강조색, 무선 출력 기능을 기여해 주신 [@KClough](https://github.com/KClough)님께 감사드립니다. [0.1.2 릴리스 노트](https://github.com/ievy3/Banana-Air/releases/tag/v0.1.2)

## 할 수 있는 일

**보고 듣기**

- **TV와 라디오를 한 앱에서.** TV는 HLS, 라디오는 MP3와 AAC 방송을 재생합니다. 방송국이 곡명을 보내면 함께 보여 줍니다.
- **꽉 채우기.** 넓은 TV 방송을 4:3 화면에 빈 띠 없이 채웁니다. 비율은 그대로이고, ↑로 되돌립니다.
- **자동으로 다시 연결.** 방송이 끊기면 두 번까지 다시 연결하고, 안 되면 이유를 알려 줍니다.
- **화면 끄기와 취침 타이머.** 누워서 들을 때 씁니다.

**채널 찾기**

- **나라별 TV와 라디오 목록.** [iptv-org](https://github.com/iptv-org/iptv), [Free-TV](https://github.com/Free-TV/IPTV), [Radio Browser](https://www.radio-browser.info)에서 받습니다.
- **휴대폰으로 채널 추가.** QR 코드를 찍고 주소를 붙여 넣거나 M3U 파일을 올립니다. 휴대폰에 설치할 것은 없습니다.
- **M3U 파일을 SD 카드에 직접 넣기.** 앱은 이 파일을 고치지 않습니다.
- **채널 검색.** 글자를 넣을 때마다 결과가 나옵니다. 한글 첫소리와 중국어 병음 첫 글자로도 찾습니다.
- **즐겨찾기, 최근 채널, 그룹.**

**휴대용 기기에 맞게**

- **한국어, 영어, 중국어 간체**로 볼 수 있습니다.
- **다섯 테마.** 픽셀 그림 테마 셋과 깔끔한 검정, 흰색이 있습니다.
- **앱에서 바로 업데이트합니다.** 새 버전이 나오면 알려 주고, 고르면 받아서 설치합니다.
- **앱 음량이 따로 있습니다.** 메뉴 소리도 음량을 따로 정하고, 방송이 나오는 동안에는 나지 않습니다.

## 설치

BananaOS가 설치된 RG DS 또는 RG DS Plus와 Wi-Fi가 필요합니다. 0.1.2를 처음 설치할 때는 SD 카드에 60MB 정도, 앱에서 업데이트할 때는 120MB 이상을 비워 두세요.

1. [최신 릴리스](https://github.com/ievy3/Banana-Air/releases/latest)에서 이름이 `-rgds.zip`으로 끝나는 설치 파일을 받습니다. 두 기기 모두 같은 파일을 사용합니다.
2. BananaOS가 든 SD 카드의 맨 위 폴더(`roms`와 `banana` 폴더가 있는 곳)에 풉니다.
3. **Apps**에서 **Banana Air**를 켜고, 첫 화면에서 A를 눌러 채널을 추가합니다.

처음에는 영어로 나옵니다. **START → Settings → General → Language**에서 한국어로 바꿀 수 있습니다.

**0.1.1에서 업데이트하려면** **START → 설정 → 업데이트와 크레딧 → 새 버전 확인**을 열고 **0.1.2 받기 → 지금 다시 시작**을 선택하세요. 0.1.0이나 0.1.2 시험판을 쓰고 있다면 ZIP을 기존 설치 위치에 덮어써 주세요. 채널 목록, 즐겨찾기와 설정은 `banana/air`에 그대로 남습니다. [지우는 방법](docs/guide.ko.md#지우기)

## 버튼

| 버튼 | 목록 | 재생 화면 |
| --- | --- | --- |
| ↑ ↓ | 한 행 이동 | TV는 ↑: 꽉 채우기, 원래 크기. 라디오는 ↑: 다음 시각화, ↓: 영상을 위 화면 전체로 |
| ← → | 6행씩 이동 | 앱 음량 조절 |
| A | 선택한 방송 재생 | 정지, 다시 재생 |
| B | 종료 확인 | 목록으로 |
| X | 선택한 채널 즐겨찾기 | 현재 방송 즐겨찾기 |
| Y | 그룹 선택 | 그룹 선택 |
| L / R | 탭 이동 | 이전·다음 채널 |
| SELECT | 재생 화면 | 목록 |
| START | 메뉴 | 메뉴 |

채널 검색, 취침 타이머, 휴대폰 페이지, 오류 문구의 뜻은 [사용 안내](docs/guide.ko.md)에 있습니다.

## 시험한 기기

| 기기 | BananaOS | Banana Air | 확인한 것 |
| --- | --- | --- | --- |
| RG DS | 0.8.1 | 시험판 0.0.18까지(0.1.0과 같은 프로그램). 앱에서 업데이트하기는 미검증 | 두 화면, 버튼, 터치, 실제 TV와 라디오 몇 개, 나라별 라디오 목록, 꽉 채우기, 화면 끄기, 종료 |
| RG DS Plus | 0.8.1 | 0.1.0, 업데이트는 0.1.1 | 두 화면, 버튼, 터치, 실제 TV와 라디오 몇 개, 나라별 목록, 꽉 채우기, 다섯 테마, 휴대폰 페이지, 메뉴 소리, 앱에서 업데이트하기, 종료 |
| RG DS Plus | 0.8.1 | 0.1.2 | 소프트웨어 렌더링으로 TV 재생과 라디오 ↔ TV 전환 확인 |

0.1.1에서 0.1.2로 업데이트하는 과정은 공개된 ARM64 앱을 QEMU에서 실행해 확인했습니다. 설치된 파일 87개가 모두 정식 ZIP과 일치했고, 재시작 후에도 채널 목록과 즐겨찾기, 설정이 유지됐습니다.

실기기 자동 시험은 음량을 0으로 두고 짧게 진행했습니다. GPU 시각화 장시간 재생, 블루투스·AirPlay 기기로 듣기, 실제 휴대폰에서 채널 추가, 배터리 사용량과 덮개 동작은 추가 확인이 필요합니다. [이전 시험 결과](docs/TEST-RESULTS.md)와 [0.1.2 시험 기록](https://github.com/ievy3/Banana-Air/releases/tag/v0.1.2)은 영어로 제공됩니다.

안 되는 것이 있으면 기기 이름과 BananaOS 버전을 적어 [이슈](https://github.com/ievy3/Banana-Air/issues)로 알려 주세요. 카드의 `banana/air/log.txt`도 도움이 됩니다. 채널은 ID로만 적히고 방송 주소는 들어 있지 않습니다.

## 알아 둘 점

- **공개 목록은 방송사가 만든 것이 아닙니다.** iptv-org, Free-TV, Radio Browser는 이용자들이 찾은 주소를 모아 둔 곳입니다. 안 나오거나 그 나라에서만 열리는 채널이 있고, 방송사가 허락한 주소인지 분명하지 않은 채널도 있습니다. 이용이 허용된 방송만 보고 들으세요.
- **무엇을 보고 듣는지 두 곳에 알리지 않습니다.** 앱은 고른 목록을 받기만 합니다.
- **앱을 켤 때 깃허브에 새 버전이 있는지 물어봅니다.** 설정에서 끌 수 있고, 고르기 전에는 아무것도 내려받지 않습니다.
- **DRM이나 로그인이 필요한 방송은 나오지 않습니다.**
- **화질은 720p까지 고릅니다.** 여러 화질을 보내는 방송이면 720p 이하에서 가장 좋은 것을 틉니다. 1080p만 보내는 방송은 끊길 수 있습니다. 첫 화면이 12초 안에 오지 않는 서버의 방송은 열리지 않습니다.
- **편성표와 녹화는 없습니다.** 덮개를 닫거나 앱에서 나가면 방송이 멈춥니다.
- **휴대폰 페이지는 암호화되지 않습니다.** QR 코드가 화면에 있는 동안만 열립니다. 집의 Wi-Fi에서 쓰세요.

## 라이선스와 크레딧

[Noctil Patchworks (@ievy3)](https://github.com/ievy3)가 개발한 Banana Air의 자체 코드는 [MIT 라이선스](LICENSE)로 배포됩니다. 저작권과 라이선스 표시를 남기면 누구나 코드를 쓰고, 고치고, 나눠 줄 수 있습니다.

FFmpeg(LGPL 3.0 이상), 별도 프로그램인 cliairplay(GPL 3.0), projectM(LGPL 2.1), Mbed TLS(Apache 2.0), QR 코드 생성 라이브러리(MIT), Unicode CLDR의 나라 이름(Unicode License v3)과 갈무리, Fusion Pixel, Noto Sans CJK KR 글꼴(SIL Open Font License 1.1)이 들어 있습니다. 각각의 라이선스는 [포함된 라이브러리와 글꼴](packaging/licenses/NOTICE.txt)에 적었습니다.

**MilkDrop 프리셋** 24개는 원본 그대로 포함했으며 저작권은 각 권리자에게 있습니다. Banana Air의 MIT 라이선스와 projectM의 LGPL은 프리셋에 적용되지 않습니다. 개별 프리셋의 재배포 허가 여부는 확인되지 않았습니다. 출처와 제작자 표기는 [프리셋 고지문](packaging/licenses/NOTICE.txt)에서 확인할 수 있습니다.

권리자나 대리인은 [GitHub 이슈로 삭제 또는 제작자 표기 정정을 요청](https://github.com/ievy3/Banana-Air/issues/new)할 수 있습니다. 파일명, 작품과의 관계, 요청 사항을 적어 주세요. 이슈는 공개되므로 개인정보는 적지 마세요. 권리자가 삭제를 요청하면 해당 프리셋을 즉시 제외합니다.
