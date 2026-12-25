// 주소로 받은 채널 목록. 받은 글은 list-<번호>.m3u에 그대로 두고, 주소와 이름은 lists.json에 적는다.
#pragma once
#include "m3u.h"
#include <vector>

namespace ba
{
	struct LinkedList
	{
		int id = 0;
		Kind kind = Kind::TV;
		std::string url, name;		// 이름을 적지 않았으면 빈 값
		std::string file() const { return "list-" + std::to_string(id) + ".m3u"; }
		std::string land() const;	// 한 나라의 목록이면 그 코드
		std::string label() const;	// 화면 이름. 주소에는 계정이 들어 있기도 해서 서버와 파일 이름만 보인다
	};

	constexpr size_t MaxLists = 30, MaxListBytes = 12 << 20;

	std::string listsJson(const std::vector<LinkedList>& v);
	bool readLists(const std::string& json, std::vector<LinkedList>& out);

	std::string iptvOrgList(const std::string& country);	// iptv-org의 나라별 목록 주소. 빈 값이면 모든 나라
	bool isIptvOrg(const std::string& url);		// 이곳의 목록에는 TV만 있다
	std::string radioBrowserList(const std::string& country);	// Radio Browser의 나라별 방송국. 많이 듣는 순서
	bool isRadioBrowser(const std::string& url);	// 이곳의 목록에는 라디오만 있다
	std::string freeTvList(const std::string& country);	// Free-TV's list of one country, or of all of them for an empty code
	bool isFreeTv(const std::string& url);		// their lists only have TV
	std::vector<std::string> freeTvCountries();	// in the order of countryBefore
	void tidyFreeTv(Channel& c);		// their group is the country's name, and circled letters after the name are notes such as "not in HD"
	bool mayBeList(const std::string& url);		// 채널 목록일 것 같은 주소(.m3u, type=m3u, Radio Browser의 /m3u/, Free-TV). 받아 봐야 확실히 안다
	// 웹 페이지 주소를 그 안의 목록 주소로: iptv-org와 Free-TV의 소개 페이지, GitHub의 파일 페이지. 다른 주소는 그대로 둔다
	std::string listAddress(const std::string& url);
	// 방송 하나의 재생목록이 아니라 채널을 적은 목록인지. 앞부분만 있어도 된다. least는 이름표(tvg-, group-title)가 붙은 항목이 몇 개여야 하는지
	bool isChannelList(const std::string& text, Kind kind, int least = 1);
}
