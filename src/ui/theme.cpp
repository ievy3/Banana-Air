#include "theme.h"
#include <algorithm>

namespace ba
{
	const Theme& theme(ThemeId id)
	{
		switch (id)
		{
		case ThemeId::Dial: return dialTheme();
		case ThemeId::Wave: return waveTheme();
		case ThemeId::Black: return blackTheme();
		case ThemeId::White: return whiteTheme();
		default: return nightTheme();
		}
	}

	Color Theme::fillOf(Face f, bool pressed) const
	{
		if (pressed) return TealHot;
		return f == Face::Main ? Main : f == Face::Normal ? Surface : f == Face::Sub ? sub : Bg;
	}

	void Theme::bareDefaults()
	{
		tabText = clock = Yellow = Cream;
		tabBg = sub = radioBg = Bg;
		Key = badge = song = Gray;
		Line = barOff = Track;
		Dim = Main = Teal;
		accent = Pick;
		onAccent = Ink;
	}

	void Theme::topBar(Canvas& c, bool overlay) const
	{
		c.fill({0, 0, lay::W, 48}, veil(Bg, overlay));
	}

	void Theme::bottomBar(Canvas& c, bool overlay) const
	{
		constexpr int h = 48;
		c.fill({0, lay::H - h, lay::W, h}, veil(Bg, overlay));
	}

	void Theme::tab(Canvas& c, Rect r) const
	{
		c.fill({r.x + (r.w - 56) / 2, r.y + r.h - 4, 56, 4}, tabText);
	}

	void Theme::nowPanel(Canvas& c, Rect r) const
	{
		c.fill(r, Surface);
	}

	void Theme::field(Canvas& c, Rect r, bool pressed) const
	{
		c.fill(r, pressed ? TealHot : Surface);
	}

	void Theme::row(Canvas& c, const Row& r) const
	{
		if (r.cursor) cursor(c, r.r);
		else if (r.pressed) c.fill(r.r, Teal);
	}

	void Theme::number(Canvas& c, int cx, int cy, const std::string& n, const Row& r) const
	{
		c.text(n, cx, cy, Font::Small, rowNote(r.cursor), Align::Center);
	}

	void Theme::volume(Canvas& c, Rect b, int percent) const
	{
		int w = b.w * percent / 100, cy = b.y + b.h / 2;
		c.fill({b.x, cy - 3, b.w, 6}, Track);
		c.fill({b.x, cy - 3, w, 6}, Gray);
		c.fill({b.x + std::clamp(w - 5, 0, b.w - 10), cy - 12, 10, 24}, Cream);
	}

	void Theme::key(Canvas& c, Rect r, Face f, const Cap& k) const
	{
		button(c, r, f, k.pressed);
		int x = r.x + r.w / 2;
		Color col = k.dead ? Muted : f == Face::Main ? Cream : Key;
		if (k.key) c.text(k.key, x, r.y + 20, Font::Small, col, Align::Center);
		else c.pixels(k.arrow, x, r.y + 20, col);
		c.text(k.label, x, r.y + 52, k.font, ink(f, k.pressed, k.dead), Align::Center, r.w - 4);
	}

	void Theme::button(Canvas& c, Rect r, Face f, bool pressed) const
	{
		if (pressed && f == Face::Main) { c.box(r, Gray); r = inset(r, 2); }	// 이미 칠해진 버튼은 누르면 테두리를 두른다
		if (pressed || f == Face::Main) c.box(r, fillOf(f, pressed));
	}

	void Theme::panel(Canvas& c, Rect r) const
	{
		c.fill(r, Surface);
	}

	void Theme::toast(Canvas& c, Rect r, Color fill) const
	{
		c.fill(r, fill);
	}
}
