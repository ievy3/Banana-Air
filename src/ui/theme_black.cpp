#include "theme_modern.h"

namespace ba
{
	namespace
	{
		struct Black : Modern
		{
			Black() : Modern(10)
			{
				Bg = rgb(0x000000); Surface = rgb(0x191919); Teal = rgb(0x282828); TealHot = rgb(0x363636); Track = rgb(0x494949);
				Cream = rgb(0xFFFFFF); Gray = rgb(0xB7B7B7); Muted = rgb(0x929292); Mint = rgb(0xF2F2F2);
				Pick = rgb(0xFAFAFA); Ink = rgb(0x080808); Orange = rgb(0xE5E5E5); Red = rgb(0x181818);
				bareDefaults();
				markShift = 5;
			}

			void tab(Canvas& c, Rect r) const override
			{
				c.roundRect({r.x + r.w / 2 - 16, r.y + r.h - 3, 32, 3}, Cream, 2);
			}

			void cursor(Canvas& c, Rect r) const override
			{
				c.roundRect(r, Pick, radius);
				if (r.w >= 80) c.roundRect({r.x + 8, r.y + r.h / 2 - 9, 3, 18}, Ink, 2);	// 자판에서는 글자 I로 보인다
			}
		};
	}

	const Theme& blackTheme() { static const Black t; return t; }
}
