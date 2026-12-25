#include "playback.h"
#include <algorithm>

namespace ba
{
	const char* errKey(Err e)
	{
		static const char* k[] = {"none", "network", "timeout", "stalled", "ended", "denied", "not-found", "unsupported", "bad-address", "tls", "audio", "list"};
		return k[(int)e];
	}

	S errText(Err e)
	{
		switch (e)
		{
		case Err::Timeout: return S::ErrTimeout;
		case Err::Stalled: return S::ErrStalled;
		case Err::Ended: return S::ErrEnded;
		case Err::Denied: return S::ErrDenied;
		case Err::NotFound: return S::ErrNotFound;
		case Err::Unsupported: return S::ErrUnsupported;
		case Err::BadAddress: return S::ErrBadAddress;
		case Err::Tls: return S::ErrTls;
		case Err::Audio: return S::ErrAudio;
		case Err::List: return S::ErrList;
		default: return S::ErrNetwork;
		}
	}

	S errHint(Err e)
	{
		switch (e)
		{
		case Err::Denied: case Err::Unsupported: return S::FixOther;
		case Err::NotFound: case Err::BadAddress: return S::FixAddress;
		case Err::Tls: return S::FixClock;
		case Err::Audio: return S::FixAudio;
		case Err::List: return S::FixList;
		default: return S::FixWifi;
		}
	}

	void Playback::restore(const Channel& c, std::vector<std::string> o)
	{
		ch = c;
		order = std::move(o);
		st = PlayState::Stopped;
	}

	void Playback::play(const Channel& c, std::vector<std::string> o, int64_t now)
	{
		order = std::move(o);
		again(c, now);
	}

	void Playback::again(const Channel& c, int64_t now)
	{
		if (hasChannel() && c.id != ch.id) nowTitle.clear();
		ch = c;
		retries = way = 0;
		heard = false;
		lastErr = Err::None;
		connect(now);
	}

	void Playback::connect(int64_t now)
	{
		nowTitle.clear();
		st = PlayState::Connecting;
		deadline = now + FirstOutputLimit;
		Channel c = ch;
		if (way > (int)ch.spare.size()) way = 0;
		if (way)
		{
			const Channel::Way& w = ch.spare[way - 1];
			c.url = w.url;
			c.referrer = w.referrer;
			c.agent = w.agent;
		}
		url = c.url;
		player.open(++req, c);
	}

	bool Playback::opened(const Channel& c) const
	{
		return url == c.url || std::any_of(c.spare.begin(), c.spare.end(), [this](const Channel::Way& w) { return w.url == url; });
	}

	// Another address can't help with the speaker, and a list isn't a broken channel. One that did play gets its retries first
	bool Playback::nextWay(Err e) const
	{
		return way < (int)ch.spare.size() && e != Err::Audio && e != Err::List && (!heard || !isTransient(e) || retries >= MaxRetries);
	}

	void Playback::stop()
	{
		if (st == PlayState::Idle) return;
		++req;	// 늦게 오는 응답은 이제 이전 번호다
		player.close();
		st = PlayState::Stopped;
		nowTitle.clear();
		lastErr = Err::None;
		retries = 0;
	}

	void Playback::clear()
	{
		stop();
		st = PlayState::Idle;
		ch = Channel();
		order.clear();
	}

	void Playback::fail(Err e, int64_t now)
	{
		++req;
		player.close();
		lastErr = e;
		nowTitle.clear();
		bool other = nextWay(e), retrying = other || (isTransient(e) && retries < MaxRetries);
		if (other)
		{
			way++;
			retries = 0;
			heard = false;
			connect(now);
		}
		else if (retrying)
		{
			deadline = now + (retries == 0 ? 2000 : 5000);
			retries++;
			st = PlayState::Waiting;
		}
		else st = PlayState::Failed;
		if (onError) onError(ch, e, retrying);
	}

	void Playback::event(const PlayerEvent& e, int64_t now)
	{
		if (e.req != req) return;
		if (st != PlayState::Connecting && st != PlayState::Playing) return;
		switch (e.type)
		{
		case PlayerEvent::FirstOutput:
			if (st == PlayState::Playing) break;
			st = PlayState::Playing;
			heard = true;
			lastErr = Err::None;
			lastOutput = stableFrom = now;
			if (onStarted) onStarted(ch);
			break;
		case PlayerEvent::Progress:
			if (st == PlayState::Playing) lastOutput = now;
			break;
		case PlayerEvent::Title: nowTitle = e.text; break;
		case PlayerEvent::Error: fail(e.err, now); break;
		}
	}

	void Playback::tick(int64_t now)
	{
		if (st == PlayState::Connecting && now >= deadline) fail(Err::Timeout, now);
		else if (st == PlayState::Playing)
		{
			if (now - lastOutput >= StallLimit) fail(Err::Stalled, now);
			else if (now - lastOutput >= 1000) stableFrom = now;	// 끊긴 동안은 안정 재생으로 세지 않는다
			else if (retries && now - stableFrom >= StableTime) retries = 0;
		}
		else if (st == PlayState::Waiting && now >= deadline) connect(now);
	}

	int Playback::orderCount(const std::function<bool(const std::string&)>& exists) const
	{
		return (int)std::count_if(order.begin(), order.end(), exists);
	}

	int Playback::orderIndex(const std::function<bool(const std::string&)>& exists) const
	{
		int n = 0;
		for (auto& id : order)
		{
			if (!exists(id)) continue;
			if (id == ch.id) return n;
			n++;
		}
		return -1;
	}

	std::string Playback::neighbor(int dir, const std::function<bool(const std::string&)>& exists) const
	{
		if (!hasChannel() || orderCount(exists) <= 1) return "";
		int n = (int)order.size();
		int at = (int)(std::find(order.begin(), order.end(), ch.id) - order.begin());
		if (at == n) at = dir > 0 ? n - 1 : 0;
		for (int k = 1; k <= n; k++)
		{
			const std::string& id = order[((at + dir * k) % n + n) % n];
			if (id != ch.id && exists(id)) return id;
		}
		return "";
	}
}
