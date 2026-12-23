// 화면에 나오는 모든 문구. 표는 strings.inc에 있고, 채널 이름과 곡 제목처럼 사용자의 자료는 옮기지 않는다.
#pragma once
#include <string>

namespace ba
{
	enum class Lang { En, Zh, Ko };		// 기본은 영어
	constexpr int LangCount = 3;

	enum class S
	{
#define STR(id, font, width, en, zh, ko) id,
#include "strings.inc"
#undef STR
		Count,
		None = Count
	};

	void setLang(Lang l);
	Lang lang();
	const char* langKey(Lang l);		// 저장용: en, zh, ko
	const char* langName(Lang l);		// 그 언어로 적은 이름
	Lang langFromKey(const std::string& key);	// 모르는 값은 영어

	const char* tr(S id);
	// {0}, {1}을 채운다
	std::string tr(S id, const std::string& a, const std::string& b = "");
	inline std::string tr(S id, int a) { return tr(id, std::to_string(a)); }
}
