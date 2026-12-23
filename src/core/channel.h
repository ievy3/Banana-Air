#pragma once
#include <string>

namespace ba
{
	enum class Kind { TV, Radio };

	// 그룹이 없는 채널로 거를 때 저장하는 값. 목록에서 읽은 그룹 이름은 앞뒤 공백을 떼므로 이 값이 될 수 없다
	constexpr const char* NoGroup = "\t";
	std::string groupLabel(const std::string& key);		// 화면에 보이는 그룹 이름

	struct Channel
	{
		std::string id;		// "tv:<tvg-id>" 또는 "tv:#<주소 해시>". 기록과 저장에는 이것만 쓴다
		Kind kind = Kind::TV;
		std::string name, group, url;	// 목록에 이름이나 그룹이 없으면 빈 값
		std::string file;	// 어느 목록에서 왔는지(상세 정보)
		int line = 0, from = 0;	// 주소가 있는 행과, 이 채널의 설명이 시작하는 행
		int number = 0;		// 목록에서 몇 번째인지. 이름이 없는 채널에 쓴다

		// 화면에 보이는 이름과 그룹. 목록에 없던 것은 현재 언어로 만든다
		std::string label() const;
		std::string groupLabel() const { return ba::groupLabel(group.empty() ? NoGroup : group); }
	};
}
