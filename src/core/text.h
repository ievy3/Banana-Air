// UTF-8 문자열 도우미. 화면에 그리기 전에 글자 경계를 지키는 데 쓴다.
#pragma once
#include <cstdint>
#include <string>

namespace ba
{
	// i 위치의 코드 포인트를 읽고 i를 다음 글자로 옮긴다. 잘못된 바이트는 U+FFFD로 하나씩 넘긴다
	inline uint32_t nextCodepoint(const std::string& s, size_t& i)
	{
		auto at = [&](size_t k) { return (unsigned char)s[k]; };
		unsigned char c = at(i);
		int n = c < 0x80 ? 0 : (c >= 0xC2 && c < 0xE0) ? 1 : (c >= 0xE0 && c < 0xF0) ? 2 : (c >= 0xF0 && c < 0xF5) ? 3 : -1;
		if (n < 0 || i + n >= s.size() + (n == 0)) { i++; return 0xFFFD; }
		if (n == 0) { i++; return c; }
		uint32_t cp = c & (0x3F >> n);
		for (int k = 1; k <= n; k++)
		{
			if ((at(i + k) & 0xC0) != 0x80) { i++; return 0xFFFD; }
			cp = cp << 6 | (at(i + k) & 0x3F);
		}
		// 너무 긴 표기, 서로게이트, 범위 밖
		if ((n == 2 && cp < 0x800) || (n == 3 && (cp < 0x10000 || cp > 0x10FFFF)) || (cp >= 0xD800 && cp < 0xE000)) { i++; return 0xFFFD; }
		i += n + 1;
		return cp;
	}

	inline bool validUtf8(const std::string& s)
	{
		for (size_t i = 0; i < s.size();)
		{
			size_t before = i;
			// 원문에 U+FFFD가 그대로 적힌 경우(3바이트)는 올바른 글자다
			if (nextCodepoint(s, i) == 0xFFFD && i - before == 1) return false;
		}
		return true;
	}

	inline std::string utf8(uint32_t c)
	{
		if (c < 0x80) return {(char)c};
		if (c < 0x800) return {(char)(0xC0 | c >> 6), (char)(0x80 | (c & 63))};
		if (c < 0x10000) return {(char)(0xE0 | c >> 12), (char)(0x80 | (c >> 6 & 63)), (char)(0x80 | (c & 63))};
		return {(char)(0xF0 | c >> 18), (char)(0x80 | (c >> 12 & 63)), (char)(0x80 | (c >> 6 & 63)), (char)(0x80 | (c & 63))};
	}

	inline std::string trim(const std::string& s)
	{
		size_t a = 0, b = s.size();
		while (a < b && (unsigned char)s[a] <= ' ') a++;
		while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
		return s.substr(a, b - a);
	}

	inline std::string lower(std::string s)
	{
		for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32;
		return s;
	}

	inline bool startsWith(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }

	inline std::string twoDigits(int n) { return n < 10 ? "0" + std::to_string(n) : std::to_string(n); }
}
