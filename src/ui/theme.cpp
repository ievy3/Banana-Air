#include "theme.h"

namespace ba
{
	const Theme& theme(ThemeId id)
	{
		switch (id)
		{
		case ThemeId::Dial: return dialTheme();
		case ThemeId::Wave: return waveTheme();
		default: return nightTheme();
		}
	}

	Color Theme::fillOf(Face f, bool pressed) const
	{
		if (pressed) return TealHot;
		return f == Face::Main ? Main : f == Face::Normal ? Teal : f == Face::Sub ? sub : Surface;
	}

	void Theme::panel(Canvas& c, Rect r) const
	{
		c.box(r, Edge);
		c.box(inset(r, 2), Surface);
	}

	void Theme::toast(Canvas& c, Rect r, Color fill) const
	{
		c.box(r, Edge);
		c.box(inset(r, 2), fill);
	}
}
