// 재생 제어: 요청 번호, 제한 시간, 재시도. 실제 재생기와 시계를 밖에서 받아서 단위 시험이 가능하다.
#pragma once
#include "channel.h"
#include "strings.h"
#include <cstdint>
#include <functional>
#include <vector>

namespace ba
{
	enum class Err { None, Network, Timeout, Stalled, Ended, Denied, NotFound, Unsupported, BadAddress, Tls, Audio, List };	// List: 방송이 아니라 채널 목록의 주소였다
	// 다시 연결하면 나아질 수 있는 오류
	inline bool isTransient(Err e) { return e == Err::Network || e == Err::Timeout || e == Err::Stalled || e == Err::Ended; }
	const char* errKey(Err e);		// 기록용
	S errText(Err e);				// 화면용 문구
	S errHint(Err e);

	struct PlayerEvent
	{
		enum Type { FirstOutput, Progress, Error, Title } type = Progress;
		uint64_t req = 0;
		Err err = Err::None;
		std::string text;
	};

	// 재생기는 하나다. open은 이전 방송의 소리를 즉시 끊고 바로 돌아온다
	class IPlayer
	{
	public:
		virtual ~IPlayer() {}
		virtual void open(uint64_t req, const Channel& ch) = 0;
		virtual void close() = 0;
		virtual bool poll(PlayerEvent& e) = 0;
		virtual void setVolume(int percent) = 0;
	};

	enum class PlayState { Idle, Connecting, Playing, Waiting, Failed, Stopped };

	class Playback
	{
	public:
		static constexpr int64_t FirstOutputLimit = 12000, StallLimit = 10000, StableTime = 30000;
		static constexpr int MaxRetries = 2;

		explicit Playback(IPlayer& p) : player(p) {}

		void restore(const Channel& ch, std::vector<std::string> order);	// 시작할 때 마지막 방송을 정지 상태로 보여 준다
		void play(const Channel& ch, std::vector<std::string> order, int64_t now);
		void again(const Channel& ch, int64_t now);	// 순서를 그대로 두고 다시 연결하거나 옆 채널로 옮긴다
		void stop();
		void clear();		// 마지막 방송도 잊는다
		void update(const Channel& c) { if (c.id == ch.id) { if (c.url != ch.url) way = 0; ch = c; } }	// 목록이 바뀌었을 때. 다음 연결부터 새 주소를 쓴다
		bool opened(const Channel& c) const;		// whether the address opened last is one of this channel's
		void tick(int64_t now);
		void event(const PlayerEvent& e, int64_t now);

		// 이전(-1), 다음(+1) 채널 ID. 갈 곳이 없으면 빈 문자열
		std::string neighbor(int dir, const std::function<bool(const std::string&)>& exists) const;
		int orderCount(const std::function<bool(const std::string&)>& exists) const;
		int orderIndex(const std::function<bool(const std::string&)>& exists) const;	// 없으면 -1

		PlayState state() const { return st; }
		bool active() const { return st == PlayState::Connecting || st == PlayState::Playing || st == PlayState::Waiting; }
		bool hasChannel() const { return st != PlayState::Idle; }
		const Channel& channel() const { return ch; }
		const std::string& title() const { return nowTitle; }
		Err error() const { return lastErr; }
		int retry() const { return retries; }
		uint64_t request() const { return req; }

		std::function<void(const Channel&)> onStarted;	// 첫 출력이 확인됨
		std::function<void(const Channel&, Err, bool retrying)> onError;

	private:
		void connect(int64_t now);
		bool nextWay(Err e) const;
		void fail(Err e, int64_t now);

		IPlayer& player;
		PlayState st = PlayState::Idle;
		Channel ch;
		std::vector<std::string> order;
		std::string nowTitle, url;
		Err lastErr = Err::None;
		uint64_t req = 0;
		int retries = 0;
		int way = 0;			// 0 is the channel's own address, then its spare ones
		bool heard = false;		// this address has played since it was chosen
		int64_t deadline = 0, lastOutput = 0, stableFrom = 0;
	};
}
