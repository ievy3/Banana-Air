#include "search.h"
#include "text.h"
#include <unordered_map>

namespace ba
{
	namespace
	{
#include "search_data.inc"
		static_assert(sizeof(Latin) == 0x250 - 0xC0 + 1 && sizeof(LatinMore) == 0x100 + 1, "한 글자에 한 칸");

		constexpr char32_t First[] = U"ㄱㄱㄴㄷㄷㄹㅁㅂㅂㅅㅅㅇㅈㅈㅊㅋㅌㅍㅎ";	// 첫소리 열아홉. 된소리는 예사소리로 찾는다

		// 병음의 첫 글자. 모르는 한자는 0
		char pinyinOf(uint32_t cp)
		{
			static const std::unordered_map<uint32_t, char> table = [] {
				std::unordered_map<uint32_t, char> t;
				for (auto& row : pinyin)
				{
					std::string s = row.han;
					for (size_t i = 0; i < s.size();) t.emplace(nextCodepoint(s, i), row.key);
				}
				return t;
			}();
			auto it = table.find(cp);
			return it == table.end() ? 0 : it->second;
		}

		bool isHan(uint32_t c) { return (c >= 0x3400 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0x20000 && c <= 0x3FFFF); }

		// 자판의 글자. 0은 건너뛰는 글자, U+FFFD는 칠 수 없는 글자
		char32_t keyOf(uint32_t c)
		{
			if (c >= 'a' && c <= 'z') return c - 32;
			if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return c;
			if (c < 0xC0) return 0;
			char base = c < 0x250 ? Latin[c - 0xC0] : c >= 0x1E00 && c < 0x1F00 ? LatinMore[c - 0x1E00] : isHan(c) ? pinyinOf(c) : 0;
			if (base) return base == ' ' ? 0 : base == '?' ? 0xFFFD : base;
			if (c >= 0xAC00 && c <= 0xD7A3) return First[(c - 0xAC00) / 588];
			if (c >= 0x3131 && c <= 0x314E)		// 첫소리만 따로 적은 이름
				switch (c)
				{
				case U'ㄲ': return U'ㄱ';
				case U'ㄸ': return U'ㄷ';
				case U'ㅃ': return U'ㅂ';
				case U'ㅆ': return U'ㅅ';
				case U'ㅉ': return U'ㅈ';
				default: return c;
				}
			// 결합 부호, 구두점과 기호, 한중일 기호, 이모지
			if ((c >= 0x300 && c < 0x370) || (c >= 0x2000 && c < 0x2C00) || (c >= 0x3000 && c < 0x3040) || c == 0x30FB || (c >= 0xFE00 && c < 0xFE70) || (c >= 0xFF00 && c < 0xFF66) || (c >= 0x1F000 && c < 0x20000)) return 0;
			return 0xFFFD;
		}

		// 두 글자로 풀어 적는 로마자와, 방송국 이름에서 표와 다르게 읽는 한자 말
		constexpr struct { const char32_t* word; const char32_t* keys; } spelled[] = {
			{U"ß", U"SS"}, {U"ẞ", U"SS"}, {U"Æ", U"AE"}, {U"æ", U"AE"}, {U"Œ", U"OE"}, {U"œ", U"OE"}, {U"Þ", U"TH"}, {U"þ", U"TH"},
			{U"调频", U"TP"}, {U"調頻", U"TP"}, {U"重庆", U"CQ"}, {U"重慶", U"CQ"}, {U"西藏", U"XZ"}, {U"藏语", U"ZY"}, {U"藏語", U"ZY"}, {U"藏族", U"ZZ"}, {U"银行", U"YH"}, {U"行业", U"HY"},
			{U"音乐", U"YY"}, {U"音樂", U"YY"}, {U"声乐", U"SY"}, {U"民乐", U"MY"}, {U"国乐", U"GY"}, {U"器乐", U"QY"}, {U"乐队", U"YD"}, {U"乐坛", U"YT"}, {U"乐器", U"YQ"}, {U"乐清", U"YQ"},
			{U"大厦", U"DS"}, {U"成长", U"CZ"}, {U"传记", U"ZJ"}, {U"番禺", U"PY"}};
	}

	std::u32string searchKey(const std::string& name)
	{
		std::u32string text, s;
		for (size_t i = 0; i < name.size();)
		{
			uint32_t c = nextCodepoint(name, i);
			text += c >= 0xFF01 && c <= 0xFF5E ? c - 0xFEE0 : c;		// 전각 문자
		}
		for (size_t i = 0; i < text.size(); i++)
		{
			if (text[i] < 0xC0) { if (char32_t k = keyOf(text[i])) s += k; continue; }
			size_t n = 0;
			for (auto& p : spelled)
			{
				if (p.word[0] != text[i]) continue;
				std::u32string w = p.word;
				if (!text.compare(i, w.size(), w)) { s += p.keys; n = w.size(); break; }
			}
			if (n) i += n - 1;
			else if (char32_t k = keyOf(text[i])) s += k;
		}
		return s;
	}

	void Search::open(const std::vector<Channel>& all)
	{
		close();
		names.reserve(all.size());
		for (auto& c : all)
		{
			std::string n = c.label();
			names.push_back(searchKey(n));
			for (char32_t k : names.back()) hangul |= k >= 0x3131 && k <= 0x314E;
			for (size_t i = 0; i < n.size() && !hanzi;) hanzi = isHan(nextCodepoint(n, i));
		}
		board = std::u32string(U"1234567890") + (hangul ? U"ㄱㄴㄷㄹㅁㅂㅅㅇㅈㅊㅋㅌㅍㅎ" : U"") + U"ABCDEFGHIJKLMNOPQRSTUVWXYZ";
		run();
	}

	bool Search::type(char32_t c)
	{
		if (query.size() >= Max) return false;
		query += c;
		run();
		return true;
	}

	bool Search::erase()
	{
		if (query.empty()) return false;
		query.pop_back();
		run();
		return true;
	}

	void Search::run()
	{
		hits.clear();
		next.clear();
		std::vector<int> later;
		for (size_t i = 0; i < names.size(); i++)
		{
			const std::u32string& n = names[i];
			if (query.empty()) { next.insert(n.begin(), n.end()); continue; }
			size_t at = n.find(query);
			if (at == n.npos) continue;
			(at ? later : hits).push_back((int)i);
			for (; at != n.npos; at = n.find(query, at + 1)) if (at + query.size() < n.size()) next.insert(n[at + query.size()]);
		}
		hits.insert(hits.end(), later.begin(), later.end());
	}

	std::string Search::text() const
	{
		std::string s;
		for (char32_t c : query) s += utf8(c);
		return s;
	}
}
