// 검정과 흰색이 공유하는 단색 조작부. 키와 누르는 자리는 기존 테마와 같다.
#pragma once
#include "theme.h"
#include <algorithm>

namespace ba
{
	class Modern : public Theme
	{
	protected:
		int radius;
		explicit Modern(int r) : radius(r) { modern = true; }

		void tab(Canvas& c, Rect r) const override
		{
			c.roundRect(inset(r, 3), tabBg, radius);
		}

		void nowPanel(Canvas& c, Rect r) const override
		{
			c.roundRect({r.x + 12, r.y + 5, r.w - 24, r.h - 6}, Surface, radius);
		}

		void field(Canvas& c, Rect r, bool pressed) const override
		{
			c.roundRect(r, pressed ? TealHot : Surface, radius);
		}

		void row(Canvas& c, const Row& r) const override
		{
			if (r.cursor) cursor(c, r.r);
			else if (r.pressed) c.roundRect(r.r, Teal, radius);
		}

		void volume(Canvas& c, Rect b, int percent) const override
		{
			int cy = b.y + b.h / 2, w = b.w * percent / 100;
			c.roundRect({b.x, cy - 3, b.w, 6}, Track, 3);
			if (w) c.roundRect({b.x, cy - 3, w, 6}, Cream, 3);
			c.roundRect({b.x + std::clamp(w - 10, 0, b.w - 20), cy - 10, 20, 20}, Cream, 10);
		}

		void controls(Canvas& c, Rect r) const override
		{
			c.roundRect({16, r.y, r.w - 32, r.h}, Surface, radius);
		}

		void keyPanel(Canvas& c, Rect r) const override
		{
			c.roundRect(r, Surface, radius);
		}

		void key(Canvas& c, Rect r, Face f, const Cap& k) const override
		{
			if (f == Face::Main || k.pressed) c.roundRect(inset(r, 3), k.pressed ? TealHot : accent, radius);
			bool main = f == Face::Main && !k.pressed;
			Color col = main ? onAccent : k.dead ? Muted : Gray;
			int x = r.x + r.w / 2;
			if (k.key) c.text(k.key, x, r.y + 22, Font::Small, col, Align::Center);
			else c.pixels(k.arrow, x, r.y + 22, col);
			c.text(k.label, x, r.y + 51, k.font, main ? onAccent : ink(f, k.pressed, k.dead), Align::Center, r.w - 10);
		}

		void button(Canvas& c, Rect r, Face f, bool pressed) const override
		{
			if (pressed && f == Face::Main) { c.roundRect(r, Gray, radius); r = inset(r, 2); }
			if (pressed || f == Face::Main || f == Face::Normal)
				c.roundRect(r, fillOf(f, pressed), radius);
		}

		void panel(Canvas& c, Rect r) const override { c.roundRect(r, Surface, radius); }
		void toast(Canvas& c, Rect r, Color fill) const override { c.roundRect(r, fill, radius); }
	};
}
