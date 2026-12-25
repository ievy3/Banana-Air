// 테마의 색과 모양. 어떤 정보를 어디에 보여 주는지는 views.cpp가 모든 테마에 똑같이 정하고, 여기서는 어떻게 생겼는지만 정한다.
// 좌표는 640x480 논리 단위다. 누르는 곳은 layout.h만 따르므로 테마가 옮기지 못한다.
// 테마를 더하는 순서는 docs/BUILD.md의 "Themes"에 있다.
#pragma once
#include "accent.h"
#include "art.h"
#include "canvas.h"
#include "core/state.h"

namespace ba
{
	struct Palette
	{
		Color Bg, Line, Dim, Teal, TealHot, Track, Key, Yellow, Cream, Mint, Gray, Orange, Pick, Red, Ink, Muted, Surface, Main;
	};

	// 버튼의 쓰임새: 가장 자주 누르는 하나, 보통, 재생 화면의 둘째 줄과 L·R, 재생 화면의 맨 아래 줄
	enum class Face { Main, Normal, Sub, Foot };

	// 재생 화면의 버튼에 적는 것. key와 arrow 가운데 하나만 있다
	struct Cap
	{
		std::string label;
		Font font;
		const char* key;
		const char* const* arrow;
		bool dead, pressed;
	};

	struct Row
	{
		Rect r;				// 커서가 차지하는 자리
		bool cursor, pressed;
	};

	class Theme : public Palette
	{
	public:
		Color tabText, tabBg;		// 고른 탭의 글자와 그 뒤의 색
		Color clock, badge;			// 시계, 채널 추가 순서 번호의 바탕
		Color sub;					// 재생 화면 둘째 줄 버튼의 바탕
		Color song, barOff, radioBg;	// 라디오 화면의 곡명, 꺼진 막대, 글자 뒤의 바탕
		Color accent, onAccent;		// the cursor and the text on it: Pick and Ink, or BananaOS's accent
		bool modern = false;			// 패널 해상도로 그리는 글꼴과 부드러운 기호
		int markShift = 0;			// 커서가 놓인 행에서 ▶를 옮기는 만큼

		void bareDefaults();
		void setAccent(const Accent& a);
		virtual ~Theme() = default;

		// ---- 위 화면
		virtual void topBar(Canvas& c, bool overlay) const;		// overlay: 영상 위에 겹쳐 그린다
		virtual void bottomBar(Canvas& c, bool overlay) const;

		// ---- 목록
		virtual void tab(Canvas& c, Rect t) const;				// 고른 탭
		virtual void nowPanel(Canvas& c, Rect r) const;
		virtual void field(Canvas& c, Rect r, bool pressed) const;		// 그룹 칸
		virtual void row(Canvas& c, const Row& r) const;
		virtual void number(Canvas& c, int cx, int cy, const std::string& n, const Row& r) const;

		// ---- 재생 화면
		virtual void controls(Canvas& c, Rect r) const { c.fill(r, Surface); }
		virtual void keyPanel(Canvas& c, Rect r) const { c.fill(r, Surface); }
		virtual void volume(Canvas& c, Rect b, int percent) const;
		virtual void key(Canvas& c, Rect r, Face f, const Cap& k) const;

		// ---- 창과 그 밖
		virtual void button(Canvas& c, Rect r, Face f, bool pressed) const;
		virtual void cursor(Canvas& c, Rect r) const = 0;			// 커서가 놓인 행이나 버튼
		virtual void panel(Canvas& c, Rect r) const;
		virtual void toast(Canvas& c, Rect r, Color fill) const;	// 알림과 음량 표시의 바탕

		// 버튼의 바탕과 그 위의 글자색
		Color fillOf(Face f, bool pressed) const;
		Color rowText(bool cursor, bool playing) const { return cursor ? onAccent : playing ? Mint : Cream; }
		Color rowNote(bool cursor) const { return cursor ? onAccent : Gray; }
		Color rowValue(bool cursor) const { return cursor ? onAccent : Key; }
		Color ink(Face, bool, bool dead = false) const { return dead ? Muted : Cream; }
	};

	const Theme& theme(ThemeId id);

	// theme_*.cpp가 하나씩 만든다
	Theme& nightTheme();
	Theme& dialTheme();
	Theme& waveTheme();
	Theme& blackTheme();
	Theme& whiteTheme();

	inline Rect inset(Rect r, int n) { return {r.x + n, r.y + n, r.w - 2 * n, r.h - 2 * n}; }
	inline Color veil(Color c, bool overlay) { if (overlay) c.a = 206; return c; }
}
