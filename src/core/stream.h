// 방송 주소를 여는 데 필요한 문자열 처리. 네트워크를 쓰지 않아서 따로 시험한다.
#pragma once
#include <string>

namespace ba
{
	std::string resolveUrl(const std::string& base, const std::string& ref);

	struct SubPlaylist
	{
		enum Type {
			None,		// 재생목록이 아니다
			HlsMedia,	// 조각 목록: 그대로 재생기에 넘긴다
			HlsKeep,	// 화질 목록이지만 소리가 따로 있어 통째로 넘겨야 한다
			Blocked,	// http, https가 아닌 조각이나 키가 들어 있다
			Locked,		// AES-128이 아닌 암호화(DRM)
			Goto,		// url을 대신 연다(고른 화질, 라디오의 .m3u나 .pls)
			Empty		// 재생목록인데 열 주소가 없다
		} type = None;
		std::string url;
		int height = 0;
	};
	// 화질이 여러 개면 maxHeight 이하에서 가장 좋은 것을 고른다. 모두 넘으면 가장 낮은 것
	SubPlaylist readSubPlaylist(const std::string& text, const std::string& base, int maxHeight);
	bool looksLikePlaylist(const std::string& head);

	// ICY 메타데이터에서 곡 제목. 없거나 UTF-8이 아니면 빈 문자열
	std::string icyTitle(const std::string& packet);

	// 광고나 서버 재시작으로 시각이 튀어도 이어지게 한다(초 단위)
	struct Timeline
	{
		double offset = 0, last = 0;
		bool started = false;
		double fix(double t)
		{
			if (started && (t + offset > last + 10 || t + offset < last - 10)) offset = last + 0.02 - t;
			started = true;
			return last = t + offset;
		}
	};
}
