// 소리 장치 하나를 방송과 메뉴 소리가 함께 쓴다. BananaOS에는 소리를 섞어 주는 서버가 없어서 장치는 한 번에 한 곳만
// 열 수 있다. 여닫는 데 시간이 걸리므로(RG DS Plus는 닫는 데 0.6초쯤) 자기 스레드에서 하고 화면을 기다리게 하지 않는다.
#pragma once
#include "airplay.h"
#include "core/cue.h"
#include <SDL.h>
#include <chrono>
#include <condition_variable>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace ba
{
	class Speaker
	{
	public:
		static constexpr int Rate = 48000, DeviceSamples = 1024;

		class Source
		{
		public:
			virtual ~Source() = default;
			virtual void fill(int16_t* out, int frames) = 0;	// 스테레오. out은 0으로 채워져 있다. 소리 스레드가 부른다
		};

		Speaker();
		~Speaker() { close(); }
		Speaker(const Speaker&) = delete;
		Speaker& operator=(const Speaker&) = delete;

		void setSource(Source* s);			// 바꾸고 돌아온 뒤에는 이전 것을 부르지 않는다
		void hold(bool on, bool radio = false);	// 방송을 여는 동안 장치를 열어 둔다
		bool ready();						// 방송이 소리를 낼 수 있는지. 장치를 여는 중이면 끝날 때까지 기다린다
		void play(Cue c, int percent);		// 메뉴 소리. 바로 돌아온다
		void close();						// 끝낼 때. 장치가 닫힐 때까지 기다리고, 그 뒤로는 소리를 내지 않는다
		void release();						// 메뉴 소리 때문에 열어 둔 장치를 닫는다. 다음 소리가 다시 연다

		// The radio can sound from an AirPlay speaker instead. TV and the menu sounds stay on the device,
		// and so does the radio once the speaker is lost, until the next station
		// An empty host is the device. now: a playing station moves there; otherwise it counts from the next one
		void setAirPlay(const AirPlayTarget& t, bool now);
		void setVolume(int percent) { air->setVolume(percent); }
		CastErr trouble() { return why.exchange(CastErr::None); }	// once after the speaker was lost
		bool casting() const { return cast; }

		// How much later than a wired device Bluetooth headphones play, in seconds. The picture waits for it
		void setLag(double s) { late = s; }
		double lag() const { return late; }
		// The Bluetooth device's own volume is in use, so the broadcast goes there unchanged. Never to the handheld's speakers
		void setOwnVolume(bool on) { own = on; }
		bool full() const { return cast || (own && viaBlue); }

		// What the broadcast sounds like before the volume is applied, for the visualizer
		void listen(bool on);
		void hear(const int16_t* pcm, int frames);			// the source calls it from the sound thread. Stereo
		void heard(std::vector<int16_t>& out);				// everything since the last call, at most EarFrames

		static std::vector<int16_t> render(Cue c);	// 모노

	private:
		using Clock = std::chrono::steady_clock;
		struct Voice { const std::vector<int16_t>* pcm; size_t at; float gain; };
		struct Route
		{
			int64_t file = 0, sec = 0, nsec = 0;
			bool operator!=(const Route& o) const { return file != o.file || sec != o.sec || nsec != o.nsec; }
		};
		static Route route();
		bool dead() const;					// m을 잡고 부른다
		void run();
		SDL_AudioDeviceID openDevice();
		void mix(int16_t* out, int frames);
		void lost(CastErr e);
		void direct(bool on, bool radio);	// opens the device or the AirPlay speaker. castLock is held

		std::vector<int16_t> sounds[CueCount];

		std::mutex m;						// 장치를 여닫는 일
		std::condition_variable cv;
		SDL_AudioDeviceID device = 0;
		Route openedRoute;
		bool held = false, failed = false, stale = false, quit = false, logged = false;
		Clock::time_point quietAt{};		// 이때까지 새 소리가 없으면 닫는다

		std::mutex mixLock;					// 섞는 일. m과 함께 잡지 않는다
		Source* source = nullptr;
		std::vector<Voice> voices;

		std::mutex castLock;				// taken before m
		std::atomic<bool> cast{false};
		std::atomic<double> late{0};
		std::atomic<bool> own{false}, viaBlue{false};	// viaBlue: the open device leads to Bluetooth
		std::atomic<CastErr> why{CastErr::None};
		bool target = false, onRadio = false;	// a speaker is chosen; a station is on
		std::unique_ptr<AirPlay> air;

		static constexpr size_t EarFrames = 4096;
		std::mutex earLock;					// taken last and only for a copy
		bool listening = false;
		std::vector<int16_t> ear;

		std::thread thread;
	};
}
