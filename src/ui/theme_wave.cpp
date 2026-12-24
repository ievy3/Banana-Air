// 파도 클럽: 바다색 바탕에 꺾쇠가 있는 물빛 커서. design/clean/b-bare
#include "theme.h"

namespace ba
{
	namespace
	{
		struct Wave : Theme
		{
			Wave()
			{
				Bg = rgb(0x0B2047); Surface = rgb(0x122E5A); Teal = rgb(0x1A4073); TealHot = rgb(0x284E7A); Track = rgb(0x36588B);
				Cream = rgb(0xF2F8FF); Gray = rgb(0xB3CBEA); Muted = rgb(0x90ACD5); Mint = rgb(0x92D9FF);
				Pick = rgb(0x70F1E7); Ink = rgb(0x092643); Orange = rgb(0xFFAEAB); Red = rgb(0xAA244D);
				bareDefaults();
				markShift = 8;
			}

			void cursor(Canvas& c, Rect r) const override
			{
				c.fill(r, Pick);
				c.pixels(art::focus, r.x + (r.w < 80 ? 9 : 14), r.y + r.h / 2, Ink);
			}
		};
	}

	const Theme& waveTheme() { static const Wave t; return t; }
}
