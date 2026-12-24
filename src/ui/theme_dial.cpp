// 다방 주파수: 짙은 갈색에 양옆 막대를 둔 살구색 커서. design/clean/b-bare
#include "theme.h"

namespace ba
{
	namespace
	{
		struct Dial : Theme
		{
			Dial()
			{
				Bg = rgb(0x241B1A); Surface = rgb(0x342624); Teal = rgb(0x49332D); TealHot = rgb(0x593F35); Track = rgb(0x62463A);
				Cream = rgb(0xFFEED6); Gray = rgb(0xD6BAA4); Muted = rgb(0xB39987); Mint = rgb(0xB3DDBB);
				Pick = rgb(0xFFB77A); Ink = rgb(0x29170F); Orange = rgb(0xFFA080); Red = rgb(0xA62729);
				bareDefaults();
			}

			void cursor(Canvas& c, Rect r) const override
			{
				c.fill(r, Pick);
				for (int x : {r.x + 6, r.x + r.w - 10}) c.fill({x, r.y + 8, 4, r.h - 16}, Ink);
			}
		};
	}

	const Theme& dialTheme() { static const Dial t; return t; }
}
