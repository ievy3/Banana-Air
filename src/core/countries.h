// 나라 이름. iptv-org 목록의 채널 ID("YTN.kr@SD")에 적힌 코드를 화면의 이름으로 바꾸고, 나라별 목록을 고를 때 쓴다. 영국은 uk다.
#pragma once
#include "channel.h"
#include <string>
#include <vector>

namespace ba
{
	// 채널 ID에 적힌 나라 코드(소문자 둘). 그 형식이 아니면 빈 값
	std::string countryOf(const std::string& id);
	std::string countryName(const std::string& code);	// 지금 언어로. 모르는 코드는 대문자로 돌려준다
	bool countryBefore(const std::string& a, const std::string& b);		// 지금 언어로 늘어놓는 순서. 그 언어를 쓰는 나라가 맨 앞이다
	char32_t countryInitial(const std::string& code);	// 첫 글자(한글은 첫소리)로 건너뛸 때 쓴다. 중국어는 영어 이름을 따른다
	std::vector<std::string> listedCountries(Kind kind);	// iptv-org에 TV가, Radio Browser에 라디오가 있는 나라. 위의 순서
}
