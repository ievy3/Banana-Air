#include "theme_modern.h"

namespace ba
{
	namespace
	{
		struct White : Modern
		{
			White() : Modern(24)
			{
				Bg = rgb(0xFFFFFF); Surface = rgb(0xF1F1F1); Teal = rgb(0xE7E7E7); TealHot = rgb(0xDEDEDE); Track = rgb(0xD2D2D2);
				Cream = rgb(0x111111); Gray = rgb(0x555555); Muted = rgb(0x737373); Mint = rgb(0x282828);
				Pick = rgb(0x171717); Ink = rgb(0xFFFFFF); Orange = rgb(0x363636); Red = rgb(0xFAFAFA);
				bareDefaults();
				tabBg = Teal;
				markShift = 8;
			}

			void cursor(Canvas& c, Rect r) const override
			{
				c.roundRect(r, Pick, radius);
				int d = r.w < 80 ? 5 : 7;
				c.roundRect({r.x + 10, r.y + (r.h - d) / 2, d, d}, Ink, d);
			}
		};
	}

	const Theme& whiteTheme() { static const White t; return t; }
}
