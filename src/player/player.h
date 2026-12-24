// 화면이 쓰는 재생기 인터페이스: 재생 제어에 그림과 소리 크기를 더했다.
#pragma once
#include "core/fetcher.h"
#include "core/update.h"
#include "speaker.h"
#include <memory>

namespace ba
{
	struct Picture
	{
		const uint8_t* plane[3] = {};	// YUV 4:2:0
		int pitch[3] = {};
		int w = 0, h = 0;
		double aspect = 16.0 / 9;		// 화면에 보일 가로세로 비율
		bool fullRange = false;
	};

	class IScreenPlayer : public IPlayer
	{
	public:
		// 보여 줄 때가 된 그림을 고른다. 새 그림이면 true. waitMs에는 다음 그림까지 남은 시간을 적는다
		virtual bool pump(int64_t nowMs, int& waitMs) = 0;
		virtual const Picture* picture() const = 0;	// 다음 pump, open, close까지 유효하다
		virtual float level() const = 0;			// 지금 나는 소리의 크기 0~1
	};

	std::unique_ptr<IScreenPlayer> makeFfPlayer(const std::string& caFile, int maxHeight, std::shared_ptr<Speaker> speaker);
	std::unique_ptr<IScreenPlayer> makeMockPlayer();	// 네트워크 없이 화면과 조작을 시험한다
	std::unique_ptr<IFetcher> makeFetcher(const std::string& caFile);
	std::unique_ptr<IFetcher> makeMockFetcher();		// 네트워크 없이 정해 둔 목록을 돌려준다
	std::unique_ptr<IUpdater> makeUpdater(const std::string& caFile);
	std::unique_ptr<IUpdater> makeMockUpdater();
	std::string findCaFile();
}
