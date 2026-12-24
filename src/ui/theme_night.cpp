// 심야 항로: 짙은 남색에 네 모서리를 찍은 달빛 커서. design/clean/b-bare
#include "theme.h"

namespace ba
{
	namespace
	{
		struct Night : Theme
		{
			Night()
			{
				Bg = rgb(0x0E1622); Surface = rgb(0x172436); Teal = rgb(0x22364A); TealHot = rgb(0x304359); Track = rgb(0x344A60);
				Cream = rgb(0xEFF4F7); Gray = rgb(0xA5B8CC); Muted = rgb(0x849AB2); Mint = rgb(0x83DACA);
				Pick = rgb(0xFFCF7B); Ink = rgb(0x231A0E); Orange = rgb(0xFFA079); Red = rgb(0xAB263F);
				bareDefaults();
				markShift = 6;
			}

			void cursor(Canvas& c, Rect r) const override
			{
				c.fill(r, Pick);
				// 작은 자판에서는 모서리와 글자 사이를 더 벌린다.
				r = inset(r, r.w < 80 ? 3 : 6);
				for (int x : {r.x, r.x + r.w - 12}) for (int y : {r.y, r.y + r.h - 4}) c.fill({x, y, 12, 4}, Ink);
				for (int x : {r.x, r.x + r.w - 4}) for (int y : {r.y, r.y + r.h - 10}) c.fill({x, y, 4, 10}, Ink);
			}
		};
	}

	const Theme& nightTheme() { static const Night t; return t; }
}
