#include "accent.h"
#include "core/json.h"
#include "theme.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace ba
{
	namespace
	{
		constexpr uint32_t Yellow = 0xF0B429;		// BananaOS's default
		constexpr struct { const char* name; uint32_t color; } Named[] = {
			{"yellow", Yellow}, {"orange", 0xF0832C}, {"blue", 0x4A9FE0}, {"red", 0xE8574D}, {"green", 0x56BF6B}, {"purple", 0xA07AE6}, {"pink", 0xEC6FA8}};

		uint32_t named(const std::string& name)
		{
			for (auto& n : Named) if (name == n.name) return n.color;
			return Yellow;
		}

		double contrast(Color a, Color b)
		{
			auto light = [](Color c) {
				auto f = [](int v) { double s = v / 255.0; return s <= 0.03928 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4); };
				return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b) + 0.05;
			};
			double x = light(a), y = light(b);
			return std::max(x, y) / std::min(x, y);
		}

		// #rgb, #rrggbb or #rrggbbaa
		bool parseColor(const std::string& v, uint32_t& out)
		{
			if ((v.size() != 4 && v.size() != 7 && v.size() != 9) || v[0] != '#' || v.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos) return false;
			std::string h = v.size() == 4 ? std::string{v[1], v[1], v[2], v[2], v[3], v[3]} : v.substr(1, 6);
			out = (uint32_t)strtoul(h.c_str(), nullptr, 16);
			return true;
		}

		std::string trim(const std::string& s)
		{
			size_t a = s.find_first_not_of(" \t\r");
			return a == std::string::npos ? "" : s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
		}

		// BananaOS's themes may have comments and a comma after the last item; JSON has neither
		std::string plainJson(const std::string& t)
		{
			std::string out;
			for (size_t i = 0; i < t.size(); i++)
			{
				if (t[i] == '"')
				{
					size_t b = i++;
					while (i < t.size() && t[i] != '"') i += t[i] == '\\' ? 2 : 1;
					out += t.substr(b, i - b + 1);
				}
				else if (!t.compare(i, 2, "//")) i = std::min(t.find('\n', i), t.size());
				else if (!t.compare(i, 2, "/*")) i = std::min(t.find("*/", i + 2), t.size() - 2) + 1;
				else
				{
					size_t last = t[i] == '}' || t[i] == ']' ? out.find_last_not_of(" \t\r\n") : std::string::npos;
					if (last != std::string::npos && out[last] == ',') out.erase(last, 1);
					out += t[i];
				}
			}
			return out;
		}

		// "user:<name>": the card's banana/themes, then the image's. "file:<path>": that file
		bool readTheme(const std::string& value, const std::string& settings, Json& out)
		{
			std::string text;
			if (!value.compare(0, 5, "file:")) return readFile(value.substr(5), text) == ReadResult::Ok && Json::parse(plainJson(text), out);
			if (value.compare(0, 5, "user:")) return false;
			const char* e = getenv("BANANA_THEMES");
			std::string name = "/" + value.substr(5) + ".json", card = e && *e ? e : settings.substr(0, settings.rfind('/') + 1) + "themes";
			if (readFile(card + name, text) != ReadResult::Ok && readFile("/usr/share/banana/themes" + name, text) != ReadResult::Ok) return false;
			return Json::parse(plainJson(text), out);
		}
	}

	std::string settingsFile()
	{
		const char* e = getenv("BANANA_SETTINGS");
		return e && *e ? e : "/data/banana/settings.conf";
	}

	Accent readAccent(const std::string& settings)
	{
		std::string text, line, name = "yellow", ink, look;
		if (readFile(settings, text) != ReadResult::Ok) return {};
		for (std::istringstream in(text); std::getline(in, line);)
		{
			size_t eq = line.find('=');
			if (eq == std::string::npos) continue;
			std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
			if (k == "accent") name = v;
			else if (k == "accent_text") ink = v;
			else if (k == "theme") look = v;
		}
		uint32_t c = named(name), own;
		Json t;
		if (readTheme(look, settings, t))
		{
			const Json& a = t["accent"];
			if (parseColor(a.str(), own) || parseColor(a["base"].str(), own)) c = own;
			else if (!a.str().empty()) c = named(a.str());
			if (parseColor(t["accents"][name.c_str()].str(), own)) c = own;		// the theme's shade of the picked one
		}
		if (c == Yellow && ink != "light") return {};
		Accent r{true, rgb(c), rgb(0x17161C)};
		if (ink == "light" || (ink != "dark" && contrast(r.base, r.ink) < contrast(r.base, rgb(0xFFFFFF)))) r.ink = rgb(0xFFFFFF);
		return r;
	}

	void Theme::setAccent(const Accent& a)
	{
		accent = Pick;
		onAccent = Ink;
		// one too close to the background would hide the cursor
		if (!a.set || contrast(a.base, Bg) < 1.5 || contrast(a.base, Surface) < 1.5) return;
		accent = a.base;
		onAccent = a.ink;
		// A forced text color can fail even on a standard accent. Black or white always reaches 4.5:1.
		if (contrast(accent, onAccent) < 4.5)
			onAccent = contrast(accent, rgb(0)) > contrast(accent, rgb(0xFFFFFF)) ? rgb(0) : rgb(0xFFFFFF);
	}

	void useAccent(const Accent& a)
	{
		for (Theme* t : {&nightTheme(), &dialTheme(), &waveTheme(), &blackTheme(), &whiteTheme()}) t->setAccent(a);
	}
}
