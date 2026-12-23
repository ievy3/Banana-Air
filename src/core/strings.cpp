#include "strings.h"

namespace ba
{
	static const char* const table[][LangCount] = {
#define STR(id, font, width, en, zh, ko) {en, zh, ko},
#include "strings.inc"
#undef STR
	};
	static const char* const keys[LangCount] = {"en", "zh", "ko"};
	static Lang current = Lang::En;

	void setLang(Lang l) { current = l; }
	Lang lang() { return current; }
	const char* langKey(Lang l) { return keys[(int)l]; }

	const char* langName(Lang l)
	{
		static const char* const names[LangCount] = {"English", "简体中文", "한국어"};
		return names[(int)l];
	}

	Lang langFromKey(const std::string& key)
	{
		for (int i = 0; i < LangCount; i++) if (key == keys[i]) return (Lang)i;
		return Lang::En;
	}

	const char* tr(S id) { return id < S::Count ? table[(int)id][(int)current] : ""; }

	std::string tr(S id, const std::string& a, const std::string& b)
	{
		std::string out;
		for (const char* p = tr(id); *p; p++)
		{
			if (p[0] == '{' && (p[1] == '0' || p[1] == '1') && p[2] == '}') { out += p[1] == '0' ? a : b; p += 2; }
			else out += *p;
		}
		return out;
	}
}
