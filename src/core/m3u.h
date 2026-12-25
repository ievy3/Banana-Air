// 채널 목록(M3U) 읽기. 파일 이름이 종류를 정하고, 목록 안의 HLS 주소는 채널 하나로 둔다.
#pragma once
#include "channel.h"
#include "strings.h"
#include <algorithm>
#include <unordered_map>
#include <vector>

namespace ba
{
	struct Issue
	{
		std::string file;
		int line = 0;
		S reason = S::None;
		bool duplicate = false;
	};

	struct ParseResult
	{
		std::vector<Channel> channels;
		std::vector<Issue> issues;	// 잘못된 항목과 중복, 행 번호 순서
		int duplicates = 0, errors = 0;
		bool failed = false;		// 쓸 수 있는 항목이 하나도 없고 잘못된 것만 있음
	};

	// playable: also leave out pages of video sites such as YouTube, which can never play here. For downloaded lists; the user's own files keep every line
	ParseResult parseM3u(const std::string& text, Kind kind, const std::string& file, bool playable = false);

	// 그룹이 여럿이면(뉴스;문화) 하나씩 부른다. 없으면 부르지 않는다
	template <class F> void eachGroup(const std::string& group, F f)
	{
		for (size_t p = 0; p <= group.size();)
		{
			size_t e = std::min(group.find(';', p), group.size()), a = p, b = e;
			while (a < b && group[a] == ' ') a++;
			while (b > a && group[b - 1] == ' ') b--;
			if (b > a) f(group.data() + a, b - a);
			p = e + 1;
		}
	}

	// 목록 파일에 적을 줄. 다시 읽으면 같은 채널이 된다. 줄바꿈처럼 목록을 깨뜨리는 글자는 바꾸고 ID도 그에 맞춘다
	std::string m3uEntry(Channel& c);
	// 목록 글에서 그 ID의 채널을 m3uEntry의 줄로 바꾼다. 빈 글이면 뺀다. 다른 줄과 순서는 그대로 둔다
	std::string editEntries(std::string text, Kind kind, const std::unordered_map<std::string, std::string>& edits);

	// http, https이고 호스트가 있으면 S::None, 아니면 이유
	S urlProblem(const std::string& url);
	bool isVideoPage(const std::string& url);	// YouTube, Twitch or Dailymotion
	std::string channelId(Kind kind, const std::string& tvgId, const std::string& url);
}
