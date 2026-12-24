#include "countries.h"
#include "strings.h"
#include <algorithm>
#include <cstring>

namespace ba
{
	namespace
	{
		struct Country { char code[3]; int listed; const char* name[LangCount]; };
		const Country table[] = {
#define COUNTRY(code, listed, en, zh, ko) {code, listed, {en, zh, ko}},
#include "countries.inc"
#undef COUNTRY
		};

		const Country* look(const std::string& code)	// 표는 코드 순서다
		{
			auto end = std::end(table);
			auto it = std::lower_bound(std::begin(table), end, code, [](const Country& c, const std::string& k) { return k.compare(c.code) > 0; });
			return it != end && code == it->code ? &*it : nullptr;
		}

		bool home(const std::string& code) { return (lang() == Lang::Ko && code == "kr") || (lang() == Lang::Zh && code == "cn"); }

		// 중국어 이름은 글자 번호로 늘어놓으면 찾을 수 없어 영어 이름의 순서를 따른다
		const char* sortName(const Country& c) { return c.name[(int)(lang() == Lang::Ko ? Lang::Ko : Lang::En)]; }
	}

	std::string countryOf(const std::string& id)
	{
		size_t at = id.rfind('@');
		if (at == std::string::npos || at < 4 || id[at - 3] != '.') return "";
		std::string c = id.substr(at - 2, 2);
		return c[0] >= 'a' && c[0] <= 'z' && c[1] >= 'a' && c[1] <= 'z' ? c : "";
	}

	std::string countryName(const std::string& code)
	{
		if (const Country* c = look(code)) return c->name[(int)lang()];
		std::string s = code;
		for (char& c : s) if (c >= 'a' && c <= 'z') c -= 32;
		return s;
	}

	bool countryBefore(const std::string& a, const std::string& b)
	{
		if (home(a) != home(b)) return home(a);
		const Country *x = look(a), *y = look(b);
		if (!x || !y) return x || (!y && a < b);
		return strcmp(sortName(*x), sortName(*y)) < 0;
	}

	char32_t countryInitial(const std::string& code)
	{
		const Country* c = look(code);
		if (!c) return U'?';
		if (home(code)) return U'*';
		const unsigned char* s = (const unsigned char*)sortName(*c);
		if (s[0] < 0x80) return s[0];
		if (s[0] < 0xE0) return U'A';		// Åland
		char32_t k = (s[0] & 15) << 12 | (s[1] & 63) << 6 | (s[2] & 63);
		if (k < 0xAC00 || k > 0xD7A3) return k;
		// 된소리는 예사소리와 함께 둔다: ㄲ→ㄱ, ㄸ→ㄷ, ㅃ→ㅂ, ㅆ→ㅅ, ㅉ→ㅈ
		int i = (k - 0xAC00) / 588;
		return U'ㄱ' + (i == 1 || i == 4 || i == 8 || i == 10 || i == 13 ? i - 1 : i);
	}

	std::vector<std::string> listedCountries(Kind kind)
	{
		std::vector<std::string> v;
		for (auto& c : table) if (c.listed & (kind == Kind::TV ? 1 : 2)) v.push_back(c.code);
		std::sort(v.begin(), v.end(), countryBefore);
		return v;
	}
}
