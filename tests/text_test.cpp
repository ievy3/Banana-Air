// 세 언어의 문구를 앱과 같은 글꼴과 배율로 재서, 제자리를 넘치거나 글꼴에 없는 글자가 있는지 본다.
//   text-test <글꼴 폴더>
#include "core/strings.h"
#include "core/text.h"
#include "ui/canvas.h"
#include <cstdio>

using namespace ba;

struct Item { S id; const char* name; Font font; int width; };
static const Item items[] = {
#define STR(id, font, width, en, zh, ko) {S::id, #id, Font::font, width},
#include "core/strings.inc"
#undef STR
};

int main(int argc, char** argv)
{
	setenv("SDL_VIDEODRIVER", "dummy", 1);
	SDL_Init(SDL_INIT_VIDEO);
	Fonts fonts;
	if (argc < 2 || !fonts.load(argv[1])) { puts("글꼴을 열 수 없음"); return 2; }
	int checks = 0, fails = 0;
	auto fail = [&](Lang l, const char* name, const std::string& why) { fails++; printf("실패 %s %s: %s\n", langKey(l), name, why.c_str()); };
	const int sizes[2][2] = {{640, 480}, {1024, 768}};
	for (auto& z : sizes)
	{
		Canvas c(SDL_CreateWindow("text", 0, 0, z[0], z[1], 0), fonts, false);
		if (!c.ok()) return 2;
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
					if (!fonts.has(f, cp)) { char b[64]; snprintf(b, sizeof b, "글꼴에 없는 글자 U+%04X", (unsigned)cp); fail(l, name, b); }
				}
			};
			for (auto& i : items)
			{
				// 파일 이름이 들어가는 문구는 긴 쪽으로, 채널 이름은 잘려도 되므로 빼고 잰다
				bool name = i.id == S::FavAdded || i.id == S::FavRemoved;
				if (!i.width) { checks++; if (!*tr(i.id)) fail(l, i.name, "빈 문구"); continue; }		// 휴대폰 페이지의 문구
				fits(i.name, name ? tr(i.id, "") : tr(i.id, i.id == S::KeepBadFile ? "radio.m3u" : "12", "12"), i.font, i.width);
			}
			for (int n = 0; n < LangCount; n++) fits("언어 이름", langName((Lang)n), Font::Body, 180);
			// 목록 아래의 버튼 안내 한 줄: [A]재생 [B]종료 [X]즐겨찾기 [Y]그룹   SELECT 재생 화면
			int row = 20 + 4 * 54 + c.width("SELECT", Font::Small) + 8 + c.width(tr(S::PlayerScreen), Font::Small) + 12;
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
	return fails ? 1 : 0;
}
