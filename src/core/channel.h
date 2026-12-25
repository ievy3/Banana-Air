#pragma once
#include <string>
#include <vector>

namespace ba
{
	enum class Kind { TV, Radio };

	// 그룹이 없는 채널로 거를 때 저장하는 값. 목록에서 읽은 그룹 이름은 앞뒤 공백을 떼므로 이 값이 될 수 없다
	constexpr const char* NoGroup = "\t";
	// 나라별로 거를 때는 NoGroup 뒤에 나라 코드를 붙인다. 받은 목록의 채널에는 나라가 있다(Channel::land)
	inline std::string countryGroup(const std::string& code) { return NoGroup + code; }
	inline bool isCountryGroup(const std::string& key) { return key.size() == 3 && key[0] == *NoGroup; }
	std::string groupLabel(const std::string& key);		// 화면에 보이는 그룹 이름

	struct Channel
	{
		std::string id;		// "tv:<tvg-id>" 또는 "tv:#<주소 해시>". 기록과 저장에는 이것만 쓴다
		Kind kind = Kind::TV;
		std::string name, group, url;	// 목록에 이름이나 그룹이 없으면 빈 값. 그룹이 여럿이면 ;로 나뉜다
		std::string referrer, agent;	// 이 값을 보내야 열리는 방송이 있다(http-referrer, http-user-agent)
		std::string file;	// 어느 목록에서 왔는지(상세 정보)
		int line = 0, from = 0;	// 주소가 있는 행과, 이 채널의 설명이 시작하는 행
		int number = 0;		// 목록에서 몇 번째인지. 이름이 없는 채널에 쓴다
		int list = 0;		// 주소로 받은 목록의 번호. 카드나 휴대폰에서 온 채널은 0
		// Other addresses of the same channel, from lists whose copy is hidden. Playback goes on to these when the first one doesn't open
		struct Way { std::string url, referrer, agent; };
		std::vector<Way> spare;
		std::string land;	// 나라 코드(소문자 둘). 채널 ID("YTN.kr@SD")나 나라별 목록의 주소에서 안다. 모르면 빈 값

		// 화면에 보이는 이름과 그룹. 목록에 없던 것은 현재 언어로 만든다
		std::string label() const;
		std::string groupLabel() const;		// 그룹이 없으면 나라 이름, 그것도 없으면 '기타'
		bool inGroup(const std::string& label) const;	// groupLabel(key)로 만든 이름의 그룹에 드는지
	};
}
