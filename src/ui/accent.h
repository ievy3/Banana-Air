// BananaOS's accent colour (Settings > Look & sound) for the cursor and the main button of every theme.
#pragma once
#include "canvas.h"
#include <string>

namespace ba
{
	struct Accent
	{
		bool set = false;	// false: each theme keeps its own cursor (no settings, an unknown value, or BananaOS's default yellow)
		Color base = rgb(0), ink = rgb(0);
	};

	// settings.conf's accent and accent_text, or a user theme's own shade, the way banana-ui works them out
	Accent readAccent(const std::string& settings);
	std::string settingsFile();			// BANANA_SETTINGS, or BananaOS's
	void useAccent(const Accent& a);	// for all themes
}
