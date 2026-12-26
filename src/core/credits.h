// 크레딧 화면에 나오는 것. 이름과 버전은 packaging/licenses/NOTICE.txt와 같아야 하고, 어긋나면 text-test가 알려 준다.
#pragma once

namespace ba
{
	constexpr const char* Maker = "Noctil Patchworks (ievy3)";	// 만든 사람의 다른 앱(Twinana의 AUTHOR)과 같은 이름
	constexpr const char* License = "MIT";		// Banana Air의 것. 전문은 저장소의 LICENSE

	struct Credit { const char* name; const char* by; const char* license; };	// by가 없으면 BananaOS에 들어 있는 것

	constexpr Credit credits[] = {
		{"FFmpeg 7.1.3", "The FFmpeg developers", "LGPL 3.0+"},
		{"Mbed TLS 3.6.8", "The Mbed TLS Contributors", "Apache 2.0"},
		{"cliairplay 0.5.34", "Music Assistant · philippe44", "GPL 3.0"},
		{"projectM 4.1.8", "The projectM Team", "LGPL 2.1"},
		{"Galmuri 2.40.4", "Lee Minseo", "OFL 1.1"},
		{"Fusion Pixel Font 2026.10.16", "TakWolf · Ark Pixel, Cubic 11, Galmuri", "OFL 1.1"},
		{"Noto Sans CJK KR 2.004", "Adobe", "OFL 1.1"},
		{"QR Code generator library 1.8.0", "Project Nayuki", "MIT"},
		{"Unicode CLDR 48", "Unicode, Inc.", "Unicode 3.0"},
		{"SDL2 · FreeType", nullptr, "zlib · FTL"},
	};
	constexpr int CreditCount = sizeof credits / sizeof *credits;
}
