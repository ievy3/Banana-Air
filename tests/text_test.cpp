// 세 언어의 문구를 앱과 같은 글꼴과 배율로 재서, 제자리를 넘치거나 글꼴에 없는 글자가 있는지 본다.
// 테마마다 글자와 바탕의 명암비도 잰다.
//   text-test <글꼴 폴더>
#include "core/app.h"
#include "core/countries.h"
#include "core/credits.h"
#include "core/layout.h"
#include "core/strings.h"
#include "core/text.h"
#include "ui/theme.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>

using namespace ba;

struct Item { S id; const char* name; Font font; int width; };
static const Item items[] = {
#define STR(id, font, width, en, zh, ko) {S::id, #id, Font::font, width},
#include "core/strings.inc"
#undef STR
};

static double luminance(Color c)
{
	auto f = [](int v) { double s = v / 255.0; return s <= 0.03928 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4); };
	return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b);
}

static double contrast(Color a, Color b)
{
	double x = luminance(a) + 0.05, y = luminance(b) + 0.05;
	return std::max(x, y) / std::min(x, y);
}

static Color over(Color c, int under)
{
	auto mix = [&](int v) { return (uint8_t)((v * c.a + under * (255 - c.a)) / 255); };
	return {mix(c.r), mix(c.g), mix(c.b)};
}

// 화면에서 실제로 겹치는 글자와 바탕만 본다. 읽는 글은 4.5:1, 누를 수 없는 버튼의 글자는 3:1
static int testContrast(const std::string& accent)
{
	int checks = 0, fails = 0;
	for (int i = 0; i < ThemeCount; i++)
	{
		const Theme& t = theme((ThemeId)i);
		auto ok = [&](const char* what, Color fg, Color bg, double min) {
			checks++;
			double r = contrast(fg, bg);
			if (r < min) { fails++; printf("실패 %s 강조색 %s 명암비 %s: %.2f < %.1f\n", themeKey((ThemeId)i), accent.c_str(), what, r, min); }
		};
		for (Color bg : {t.Bg, t.Surface})
		{
			ok("본문", t.Cream, bg, 4.5);
			ok("설명", t.Gray, bg, 4.5);
			ok("재생 중", t.Mint, bg, 4.5);
			ok("실패", t.Orange, bg, 4.5);
			ok("값과 단축키", t.Key, bg, 4.5);
			ok("별", t.Yellow, bg, 4.5);
		}
		// 4:3 방송 위에 겹치는 반투명한 머리글과 채널명. 영상이 새까맣거나 새하얄 때
		for (int video : {0, 255})
		{
			Color bg = over(veil(t.Bg, true), video);
			for (Color fg : {t.Cream, t.Gray, t.Mint, t.Orange, t.clock, t.Key}) ok("영상 위의 글", fg, bg, 4.5);
		}
		ok("시계", t.clock, t.Bg, 4.5);
		ok("곡명", t.song, t.radioBg, 4.5);
		ok("곡명이 없을 때의 그룹", t.Gray, t.radioBg, 4.5);
		ok("고른 탭", t.tabText, t.tabBg, 4.5);
		ok("버튼 표시", t.Ink, t.badge, 4.5);
		ok("느낌표", t.Ink, t.Orange, 4.5);
		ok("LIVE", t.Cream, t.Red, 4.5);
		ok("누르고 있는 재생 중인 행", t.Mint, t.Teal, 4.5);
		ok("누르고 있는 행의 설명", t.Gray, t.Teal, 4.5);
		ok("cursor on the background", t.accent, t.Bg, 1.5);
		ok("cursor on a panel", t.accent, t.Surface, 1.5);
		ok("커서 행의 이름", t.rowText(true, false), t.accent, 4.5);
		ok("커서 행의 재생 중", t.rowText(true, true), t.accent, 4.5);
		ok("커서 행의 설명", t.rowNote(true), t.accent, 4.5);
		ok("커서 행의 값", t.rowValue(true), t.accent, 4.5);
		for (Face f : {Face::Main, Face::Normal, Face::Sub, Face::Foot}) for (bool down : {false, true})
		{
			ok(down ? "누른 버튼" : "버튼", t.ink(f, down), t.fillOf(f, down), 4.5);
			if (f == Face::Main && t.modern && !down) ok("main button", t.onAccent, t.accent, 4.5);
			if (f == Face::Main) continue;	// 단축키는 이름과 같은 색으로 적고, 누를 수 없을 때는 주 버튼으로 그리지 않는다
			ok("버튼의 단축키", t.Key, t.fillOf(f, down), 4.5);
			ok("누를 수 없는 버튼", t.ink(f, down, true), t.fillOf(f, down), 3);
		}
	}
	printf("명암비(%s) %d개 확인, %d개 실패\n", accent.c_str(), checks, fails);
	return fails;
}

// BananaOS's accent: which colour is read from its settings and themes, and the contrast in every theme with each of them
static int testAccent()
{
	namespace fs = std::filesystem;
	char tmp[] = "/tmp/banana-air-accent-XXXXXX";
	if (!mkdtemp(tmp)) { puts("실패 mkdtemp"); return 1; }
	const std::string dir = tmp, conf = dir + "/settings.conf";
	fs::create_directory(dir + "/themes");
	unsetenv("BANANA_THEMES");
	int checks = 0, fails = 0;
	auto put = [](const std::string& path, const std::string& text) { std::ofstream(path) << text; };
	auto check = [&](const std::string& what, bool good) { checks++; if (!good) { fails++; printf("실패 accent: %s\n", what.c_str()); } };
	auto hex = [](Color c) { return c.r << 16 | c.g << 8 | c.b; };
	auto own = [](const Theme& t) { return !memcmp(&t.accent, &t.Pick, sizeof(Color)) && !memcmp(&t.onAccent, &t.Ink, sizeof(Color)); };
	Accent requested;
	// settings.conf -> the cursor's colour in Night Voyage, or -1 when every theme keeps its own
	auto read = [&](const std::string& text) {
		put(conf, text);
		requested = readAccent(conf);
		useAccent(requested);
		bool all = true;
		for (int i = 0; i < ThemeCount; i++) all = all && own(theme((ThemeId)i));
		return all ? -1 : hex(theme(ThemeId::Night).accent);
	};
	auto ink = [&] { return hex(requested.ink); };

	fails += testContrast("own");		// before anything is read
	useAccent(readAccent(conf));
	for (int i = 0; i < ThemeCount; i++) check("no settings file", own(theme((ThemeId)i)));
	for (const char* s : {"", "volume = 50\n", "accent =\n", "accent = teal\n", "accent = yellow\n", "accent = yellow\naccent_text = dark\n", "theme = user:missing\n", "accent"}) check(s, read(s) == -1);

	const struct { const char* name; int color; } names[] = {{"orange", 0xF0832C}, {"blue", 0x4A9FE0}, {"red", 0xE8574D}, {"green", 0x56BF6B}, {"purple", 0xA07AE6}, {"pink", 0xEC6FA8}};
	for (auto& n : names)
	{
		for (const char* mode : {"auto", "light", "dark"})
		{
			std::string label = std::string(n.name) + "/" + mode;
			check(label, read(std::string("theme = dark\naccent = ") + n.name + "\naccent_text = " + mode + "\n") == n.color);
			for (int i = 0; i < ThemeCount; i++) check(label + " in every theme", hex(theme((ThemeId)i).accent) == n.color);
			fails += testContrast(label);
		}
	}
	check("spaces and CRLF", read("  accent=blue \r\n") == 0x4A9FE0);
	check("light text", read("accent = blue\naccent_text = light\n") == 0x4A9FE0 && ink() == 0xFFFFFF);
	check("dark text", read("accent = blue\naccent_text = dark\n") == 0x4A9FE0 && ink() == 0x17161C);
	check("keep readable text", hex(theme(ThemeId::Night).onAccent) == ink());
	check("yellow with light text", read("accent = yellow\naccent_text = light\n") == 0xF0B429 && ink() == 0xFFFFFF);
	fails += testContrast("yellow/light");

	const std::string user = dir + "/themes/mine.json", mine = "theme = user:mine\naccent = blue\n";
	put(user, "{\n // a comment, with a \"quote\n \"base\": \"dark\", /* one\n more */ \"accent\": \"#3cc6e8\",\n \"preview\": \"a//b.png\", \"list\": [1, \"#123\",],\n}\n");
	check("a user theme's accent", read(mine) == 0x3CC6E8);
	check("a theme by its path", read("theme = file:" + user + "\n") == 0x3CC6E8);
	put(user, R"({"accents": {"green": "#30d158", "blue": "#0a84ff"}})");
	check("a theme's shade of the picked accent", read(mine) == 0x0A84FF);
	check("an accent the theme has no shade of", read("theme = user:mine\naccent = red\n") == 0xE8574D);
	put(user, R"({"accent": {"base": "#f0a", "light": "#ffccee"}})");
	check("accent.base", read(mine) == 0xFF00AA);
	put(user, R"({"accent": "purple"})");
	check("an accent by name", read(mine) == 0xA07AE6);
	for (const char* broken : {"{\"accent\": \"#3cc6e8\"", "{/*", "\"", "/", "[1]", ""}) { put(user, broken); check(std::string("a broken theme: ") + broken, read(mine) == 0x4A9FE0); }

	// custom colours, also greys where neither of BananaOS's two inks reads, and ones that would hide the cursor
	for (const char* c : {"#3cc6e8", "#7a7a7a", "#767676", "#7b7b7b", "#0000ff", "#000000", "#ffffff", "#0e1622", "#f1f1f1", "#ffe68a"})
	{
		put(user, std::string("{\"accent\": \"") + c + "\"}");
		for (const char* mode : {"auto", "light", "dark"})
		{
			read(mine + "accent_text = " + mode + "\n");
			fails += testContrast(std::string(c) + "/" + mode);
		}
	}
	useAccent({});
	fs::remove_all(dir);
	printf("강조색 %d개 확인, %d개 실패\n", checks, fails);
	return fails;
}

// 크레딧의 이름과 버전이 설치 ZIP에 넣는 안내와 같은지, 빠진 것이 없는지.
// 안내에서 함께 넣은 것은 "이름 버전"으로 시작하는 문단이고 Source 줄이 있다. BananaOS의 것은 "not included" 줄에 이름만 있다.
static int testCredits(const std::string& root)
{
	std::string notice = root + "/packaging/licenses/NOTICE.txt";
	std::ifstream f(notice);
	std::string line, head, fromOs;
	std::vector<std::string> shipped;		// Source 줄이 있는 문단의 첫 줄
	while (std::getline(f, line))
	{
		if (line.compare(0, 10, "  Source: ") == 0) shipped.push_back(head);
		else if (!line.empty() && line[0] != ' ') head = line;
		if (line.find(" are not included") != std::string::npos) fromOs = line.substr(0, line.find(" are not included"));
	}
	int fails = 0;
	auto fail = [&](const std::string& why) { fails++; printf("실패 크레딧: %s\n", why.c_str()); };
	// 만든 사람과 Banana Air의 라이선스는 화면, 안내, LICENSE가 모두 같아야 한다
	auto whole = [](const std::string& path) { std::ifstream in(path); return std::string(std::istreambuf_iterator<char>(in), {}); };
	std::string license = whole(root + "/LICENSE"), by = std::string(" ") + Maker, title = std::string(License) + " License";
	if (license.compare(0, title.size() + 1, title + "\n") || license.find("Copyright (c) 2026" + by + "\n") == std::string::npos) fail("LICENSE가 화면과 다름");
	if (whole(notice).find("Banana Air is made by" + by + ".\n  Copyright (c) 2026" + by + ". " + title + "\n") == std::string::npos) fail("NOTICE.txt의 Banana Air가 화면과 다름");
	if (shipped.empty()) fail(notice + "에서 읽은 것이 없음");
	std::string os;
	size_t n = 0;
	for (auto& c : credits)
	{
		std::string name = c.name;
		if (!c.by) { os = name; continue; }
		std::string want = n < shipped.size() ? shipped[n] : "";
		n++;
		// 버전 바로 뒤에서 끝나야 한다(8.0과 8.0.1을 같다고 보지 않게)
		char next = want.size() > name.size() ? want[name.size()] : ' ';
		if (want.compare(0, name.size(), name) || (next != ' ' && next != ',')) fail(name + " / NOTICE.txt에는 " + want);
		if (name.empty() || !isdigit((unsigned char)name.back())) fail(name + "에 버전이 없음");
	}
	if (n != shipped.size()) fail("함께 넣은 것이 NOTICE.txt에는 " + std::to_string(shipped.size()) + "개, 화면에는 " + std::to_string(n) + "개");
	size_t dot = os.find(" · ");
	if (dot == std::string::npos || os.replace(dot, 4, " and ") != fromOs) fail("BananaOS의 것이 " + os + " / NOTICE.txt에는 " + fromOs);
	printf("크레딧 %d개 확인, %d개 실패\n", CreditCount, fails);
	return fails;
}

// 부드러운 글꼴: 빠진 글자를 다른 글꼴에서 빌리는지, 중국어일 때만 한자를 간체 자형으로 바꾸는지
static int testSmooth(Fonts& fonts)
{
	int checks = 0, fails = 0;
	auto ok = [&](const char* what, bool good) { checks++; if (!good) { fails++; printf("실패 부드러운 글꼴: %s\n", what); } };
	setLang(Lang::Ko);
	auto box = fonts.glyph(Font::Body, 0x25A1, 34).bits;
	std::string names = "ČT24ŁódźKanalıőşğПершийїєЉΕλλάδα";
	for (size_t i = 0; i < names.size();)
	{
		uint32_t cp = nextCodepoint(names, i);
		auto& g = fonts.glyph(Font::Body, cp, 34);
		ok("채널 이름의 글자", fonts.has(Font::Body, cp, true) && g.w > 0 && g.advance > 0 && g.bits != box);
	}
	auto bits = [&](Lang l, uint32_t cp) { setLang(l); return fonts.glyph(Font::Body, cp, 34).bits; };
	for (uint32_t cp : {0x76F4u, 0x8FD4u, 0x5168u})		// 直 返 全
	{
		auto ko = bits(Lang::Ko, cp);
		ok("간체 자형", bits(Lang::Zh, cp) != ko && bits(Lang::En, cp) == ko);
	}
	for (uint32_t cp : {0xAC00u, 0x41u, 0x4E00u}) ok("자형이 하나인 글자", bits(Lang::Zh, cp) == bits(Lang::Ko, cp));	// 가 A 一
	printf("부드러운 글꼴 %d개 확인, %d개 실패\n", checks, fails);
	return fails;
}

int main(int argc, char** argv)
{
	setenv("SDL_VIDEODRIVER", "dummy", 1);
	SDL_Init(SDL_INIT_VIDEO);
	Fonts fonts;
	if (argc < 2 || !fonts.load(argv[1])) { puts("글꼴을 열 수 없음"); return 2; }
	int checks = 0, fails = 0;
	auto fail = [&](Lang l, const char* name, const std::string& why) { fails++; printf("실패 %s %s: %s\n", langKey(l), name, why.c_str()); };
	const int sizes[2][2] = {{640, 480}, {1024, 768}};
	for (auto& z : sizes) for (bool modern : {false, true})
	{
		Canvas c(SDL_CreateWindow("text", 0, 0, z[0], z[1], 0), fonts, false);
		if (!c.ok()) return 2;
		c.setModern(modern);
		for (int k = 0; k < LangCount; k++)
		{
			Lang l = (Lang)k;
			setLang(l);
			auto fits = [&](const char* name, const std::string& s, Font f, int max) {
				checks++;
				int w = c.width(s, f);
				if (w > max) fail(l, name, std::to_string(z[0]) + "에서 " + std::to_string(w) + " > " + std::to_string(max) + "  " + s);
				f = c.pick(s, f);
				for (size_t i = 0; i < s.size();)
				{
					uint32_t cp = nextCodepoint(s, i);
					if (!fonts.has(f, cp, modern)) { char b[64]; snprintf(b, sizeof b, "글꼴에 없는 글자 U+%04X", (unsigned)cp); fail(l, name, b); }
				}
			};
			for (auto& i : items)
			{
				// 파일 이름이 들어가는 문구는 긴 쪽으로, 채널 이름은 잘려도 되므로 빼고 잰다
				bool name = i.id == S::FavAdded || i.id == S::FavRemoved;
				if (!i.width) { checks++; if (!*tr(i.id)) fail(l, i.name, "빈 문구"); continue; }		// 휴대폰 페이지의 문구
				fits(i.name, name ? tr(i.id, "") : tr(i.id, i.id == S::KeepBadFile ? "radio.m3u" : "12", "12"), i.font, i.width);
			}
			// 재생 화면의 버튼. 본문 크기로 꽉 차면 views.cpp가 작은 글자를 쓴다
			for (S b : {S::Prev, S::VolDown, S::VolUp, S::Next, S::List, S::Favorite, S::Group, S::Back, S::Menu, S::Stop, S::Cancel, S::Retry, S::WatchAgain, S::ListenAgain})
				fits("재생 화면의 버튼", tr(b), c.width(tr(b), Font::Body) > 106 ? Font::Small : Font::Body, 106);
			fits("창의 닫기", std::string("B ") + tr(S::Close), Font::Small, 92);
			fits("General settings hint", std::string(tr(S::SetLanguage)) + " · " + tr(S::SetStartTab), Font::Small, 584);
			fits("Display settings hint", std::string(tr(S::SetTheme)) + " · " + tr(S::SetSystemAccent) + " · " + tr(S::SetWaves), Font::Small, 584);
			fits("Playback settings hint", std::string(tr(S::SetSounds)) + " · " + tr(S::SetSleep), Font::Small, 584);
			fits("Playback settings hint with output", std::string(tr(S::SetSounds)) + " · " + tr(S::SetSleep) + " · " + tr(S::MenuOutput), Font::Small, 584);
			fits("크레딧의 만든 사람", tr(S::CreditsMadeBy, Maker), Font::Small, 500 - 24 - c.width(License, Font::Small));
			for (const char* k : {App::shelfName(App::Shelf::IptvOrg), App::shelfName(App::Shelf::FreeTv), tr(S::TabRadio)}) fits("나라 창의 제목", tr(S::TitleCountries) + std::string(" · ") + k, Font::Title, 470);
			fits("the note of a list", tr(S::ChannelCount, 12345) + " · " + tr(S::ListTwins, 12345), Font::Small, 584);
			fits("the result of a list", tr(S::ListDone, "12345", tr(S::ListTwins, 12345)), Font::Small, 572);
			int tall = 0;
			for (auto& k : credits)
			{
				int right = c.width(k.license, Font::Small) + 24;
				tall += lay::creditH(c.width(k.name, Font::Small), c.width(k.by ? k.by : tr(S::CreditsFromOs), Font::Small), right - 24);
				fits("크레딧의 이름", k.name, Font::Small, 580 - right);
				fits("크레딧의 만든 이", k.by ? k.by : tr(S::CreditsFromOs), Font::Small, 580 - right);
			}
			checks++;
			if (tall > lay::credits.h) fail(l, "크레딧의 전체 높이", std::to_string(tall));
			for (int n = 0; n < LangCount; n++) fits("언어 이름", langName((Lang)n), Font::Body, 180);
			// 목록 아래의 버튼 안내 한 줄: [A]재생 [B]종료 [X]즐겨찾기 [Y]그룹   SELECT 재생 화면
			int row = 16 + 4 * 44 + c.width("SELECT", Font::Small) + 8 + c.width(tr(S::PlayerScreen), Font::Small) + 16;
			for (S h : {S::Play, S::Exit, S::Favorite, S::Group}) row += c.width(tr(h), Font::Small);
			checks++;
			if (row > 640) fail(l, "버튼 안내", std::to_string(row));
			fits("파일과 행", "radio.m3u " + tr(S::LineNo, 12345), Font::Small, 214);
			fits("다시 읽은 결과", tr(S::LoadedShort, "1234", "1234") + " · " + tr(S::Duplicates, 123) + " · " + tr(S::Errors, 123), Font::Small, 588);
			for (S b : {S::TitlePhone, S::Reload, S::Exit, S::Menu}) fits("빈 화면의 버튼", std::string(b == S::Menu ? "START  " : "A  ") + tr(b), Font::Body, 264);
			fits("추가와 교체 알림", tr(S::PhoneAddedN, 40000) + " · " + tr(S::PhoneUpdatedN, 40000), Font::Small, 572);
			int lines = 0;
			for (S b : {S::PhoneStep1, S::PhoneStep2, S::PhoneStep3})
			{
				Font f = c.pick(tr(b), Font::Small);
				for (auto& t : c.wrap(tr(b), f, lay::qrText.w - 38, 9)) { fits("QR 옆의 순서", t, f, lay::qrText.w - 38); lines++; }
			}
			checks++;
			if (lines > 9) fail(l, "QR 옆의 순서", std::to_string(lines) + "줄");
			fits("휴대폰으로 열 주소", "192.168.100.100:8090/wwwwwwww", Font::Body, 584);
			fits("휴대폰 목록의 행", "phone-radio " + tr(S::LineNo, 12), Font::Small, 214);
			for (S b : {S::Prev, S::Next, S::Menu, S::Stop, S::Cancel, S::Retry, S::WatchAgain, S::ListenAgain}) fits("목록의 조작 버튼", tr(b), Font::Small, 122);
			fits("종료 창의 버튼", tr(S::Cancel), Font::Body, 190);
			fits("메뉴의 종료", tr(S::Exit), Font::Body, 190);
		}
	}
	printf("문구 %d개 확인, %d개 실패\n", checks, fails);
	return testAccent() + testSmooth(fonts) + testCredits(std::string(argv[1]) + "/../..") + fails ? 1 : 0;
}
