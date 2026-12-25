// Sends the radio's sound to one AirPlay speaker through cliairplay, a separate program (GPL-3.0).
// PCM goes to its stdin at playing speed and must never pause: after a gap some speakers stay silent.
#pragma once
#include "core/receiver.h"
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace ba
{
	struct AirPlayTarget
	{
		std::string sender, host, txt;		// the program, the speaker's address, and its mDNS TXT record
		int port = 7000;
		static constexpr int LeadMs = 2500;		// LinkPlay speakers run dry with much less
	};

	class AirPlay
	{
	public:
		using Pull = std::function<void(int16_t*, int)>;	// 48 kHz stereo; fills a buffer that is already silent

		AirPlay(Pull pull, std::function<void(CastErr)> lost);
		~AirPlay();
		AirPlay(const AirPlay&) = delete;
		AirPlay& operator=(const AirPlay&) = delete;

		void setTarget(const AirPlayTarget& t, bool now);	// now: a running session moves there. Otherwise the next one does
		void start();				// connects, or drops what is still queued when already playing (a new station)
		void stop();				// silent at once. Returns before the session has ended
		void setVolume(int percent) { volume = percent; }
		bool wanted();				// started, and not lost since

	private:
		void run();
		bool session(const AirPlayTarget& target);		// false when the speaker was lost or never answered
		bool halted();

		AirPlayTarget next;
		CastErr why = CastErr::None;			// only this object's thread uses it
		const Pull pull;
		const std::function<void(CastErr)> lost;		// called from this object's thread
		std::atomic<int> volume{0};
		std::mutex m;
		std::condition_variable cv;
		bool want = false, again = false, moved = false, quit = false;
		std::thread thread;
	};
}
