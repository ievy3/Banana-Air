#include "speaker.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <dlfcn.h>
#include <sys/stat.h>

namespace ba
{
	namespace
	{
		constexpr size_t MaxVoices = 4;
		constexpr auto KeepOpen = std::chrono::seconds(20);
		constexpr auto StopGrace = std::chrono::seconds(5);
		constexpr auto RouteCheck = std::chrono::seconds(1);

		struct Note { float hz; int ms; };		// hz가 0이면 쉼
		struct Tune { float amp; std::vector<Note> notes; };

		// amp는 음량 100%일 때 가장 큰 순간의 크기다. 기본 음량(60%)에서 BananaOS의 메뉴 소리와 비슷하게 맞췄다
		const Tune& tune(Cue c)
		{
			static const Tune t[CueCount] = {
				{0, {}},
				{0.44f, {{1175, 32}}},
				{0.60f, {{988, 28}, {1319, 60}}},
				{0.70f, {{784, 40}, {1175, 100}}},
				{0.70f, {{784, 40}, {523, 100}}},
				{0.66f, {{1047, 40}, {1319, 40}, {1568, 110}}},
				{0.66f, {{1319, 40}, {880, 100}}},
				{0.70f, {{262, 50}, {0, 25}, {262, 80}}},
			};
			return t[(int)c];
		}

		// ALSA는 설정을 프로세스마다 한 번만 읽는다. 잊게 해야 새로 열 때 바뀐 출력으로 간다. SDL이 불러 둔 것이 없으면 할 일도 없다
		void forgetAlsaConfig()
		{
			void* lib = dlopen("libasound.so.2", RTLD_LAZY | RTLD_NOLOAD);
			if (!lib) return;
			if (auto forget = (int (*)())dlsym(lib, "snd_config_update_free_global")) forget();
			dlclose(lib);
		}
	}

	// 배음이 조금 있는 둥근 음을 짧게 울린다. 음마다 곧바로 커졌다가 잦아든다
	std::vector<int16_t> Speaker::render(Cue c)
	{
		std::vector<double> wave;
		const Tune& t = tune(c);
		double peak = 0;
		for (const Note& n : t.notes)
		{
			int len = Rate * n.ms / 1000, attack = Rate * 2 / 1000, release = Rate * 6 / 1000;
			for (int i = 0; i < len; i++)
			{
				double x = 2 * M_PI * n.hz * i / Rate;
				double env = std::exp(-3.0 * i / len) * std::min({1.0, (double)i / attack, (double)(len - i) / release});
				wave.push_back(env * (std::sin(x) + 0.25 * std::sin(3 * x) + 0.1 * std::sin(5 * x)));
				peak = std::max(peak, std::fabs(wave.back()));
			}
		}
		std::vector<int16_t> out(wave.size());
		for (size_t i = 0; i < wave.size(); i++) out[i] = (int16_t)std::lrint(wave[i] / peak * t.amp * 32767);
		return out;
	}

	Speaker::Speaker()
	{
		for (int i = 0; i < CueCount; i++) sounds[i] = render((Cue)i);
		voices.reserve(MaxVoices);
		air = std::make_unique<AirPlay>([this](int16_t* out, int frames) {
			std::lock_guard<std::mutex> l(mixLock);
			if (source && cast) source->fill(out, frames);
		}, [this](CastErr e) { lost(e); });
		thread = std::thread([this] { run(); });
	}

	void Speaker::close()
	{
		setSource(nullptr);
		{ std::lock_guard<std::mutex> c(castLock); cast = false; }
		air.reset();
		{ std::lock_guard<std::mutex> l(m); quit = true; }
		cv.notify_all();
		if (thread.joinable()) thread.join();
	}

	void Speaker::setSource(Source* s)
	{
		std::lock_guard<std::mutex> l(mixLock);
		source = s;
	}

	// 이어폰을 꽂거나 블루투스가 이어지면 BananaOS가 이 파일을 새것으로 바꾼다. 새 출력은 장치를 다시 열어야 쓸 수 있다
	Speaker::Route Speaker::route()
	{
		struct stat s;
		if (stat("/etc/asound.conf", &s) != 0) return {};
		return {(int64_t)s.st_ino, (int64_t)s.st_mtim.tv_sec, (int64_t)s.st_mtim.tv_nsec};
	}

	// 블루투스가 끊기는 것처럼 쓰던 장치가 사라졌는지. SDL은 이때 오류 없이 소리만 버린다
	bool Speaker::dead() const { return SDL_GetAudioDeviceStatus(device) == SDL_AUDIO_STOPPED; }

	void Speaker::setAirPlay(const AirPlayTarget& t, bool now)
	{
		std::lock_guard<std::mutex> c(castLock);
		target = !t.host.empty();
		if (target) air->setTarget(t, now);
		if (now && onRadio) direct(true, true);
	}

	// The AirPlay thread calls it
	void Speaker::lost(CastErr e)
	{
		std::lock_guard<std::mutex> c(castLock);
		if (!cast || air->wanted()) return;		// switched or started again meanwhile
		cast = false;
		why = e;
		{ std::lock_guard<std::mutex> l(m); held = true; failed = false; }
		cv.notify_all();
	}

	void Speaker::hold(bool on, bool radio)
	{
		std::lock_guard<std::mutex> c(castLock);
		onRadio = on && radio;
		direct(on, radio);
	}

	void Speaker::direct(bool on, bool radio)
	{
		bool send = on && radio && target;
		cast = send;
		if (send) { air->start(); on = false; }		// the device is then only opened for menu sounds
		else air->stop();
		Route r = on ? route() : Route();
		{
			std::lock_guard<std::mutex> l(m);
			held = on;
			if (on)
			{
				failed = false;
				if (device && (r != openedRoute || dead())) stale = true;
			}
			// 방송을 멈추면 곧 메뉴를 누르기 쉽다. 바로 닫으면 다시 여느라 그 소리가 늦는다
			else if (device && !stale) quietAt = std::max(quietAt, Clock::now() + StopGrace);
		}
		cv.notify_all();
	}

	bool Speaker::ready()
	{
		if (cast) return true;
		std::unique_lock<std::mutex> l(m);
		cv.wait(l, [&] { return !held || failed || quit || (device && !stale); });
		return held && device && !stale;
	}

	void Speaker::play(Cue c, int percent)
	{
		const std::vector<int16_t>& pcm = sounds[(int)c];
		if (pcm.empty() || percent <= 0) return;
		Route r = route();
		bool open;
		{
			std::lock_guard<std::mutex> l(m);
			if (device && (r != openedRoute || dead())) stale = true;
			open = device && !stale;
			failed = false;
			quietAt = Clock::now() + KeepOpen;
		}
		{
			std::lock_guard<std::mutex> l(mixLock);
			if (!open) voices.clear();		// 여는 동안 여러 번 눌러도 마지막 소리만 낸다
			else if (voices.size() >= MaxVoices) voices.erase(voices.begin());
			voices.push_back({&pcm, 0, percent * percent / 10000.f});	// 귀에는 제곱이 고르게 들린다
		}
		cv.notify_all();
	}

	void Speaker::listen(bool on)
	{
		std::lock_guard<std::mutex> l(earLock);
		listening = on;
		ear.clear();
	}

	void Speaker::hear(const int16_t* pcm, int frames)
	{
		std::lock_guard<std::mutex> l(earLock);
		if (!listening) return;
		ear.insert(ear.end(), pcm, pcm + frames * 2);
		if (ear.size() > EarFrames * 2) ear.erase(ear.begin(), ear.end() - EarFrames * 2);
	}

	void Speaker::heard(std::vector<int16_t>& out)
	{
		out.clear();
		std::lock_guard<std::mutex> l(earLock);
		out.swap(ear);
	}

	void Speaker::release()
	{
		{ std::lock_guard<std::mutex> l(m); quietAt = {}; }
		cv.notify_all();
	}

	void Speaker::run()
	{
		std::unique_lock<std::mutex> l(m);
		for (;;)
		{
			bool want = !quit && (held || Clock::now() < quietAt);
			if (device && (stale || !want))
			{
				SDL_AudioDeviceID d = device;
				device = 0;
				stale = false;
				l.unlock();
				SDL_CloseAudioDevice(d);
				l.lock();
			}
			else if (quit) return;
			else if (!device && want && !failed)
			{
				l.unlock();
				Route r = route();
				forgetAlsaConfig();
				SDL_AudioDeviceID d = openDevice();
				if (!d) { std::lock_guard<std::mutex> v(mixLock); voices.clear(); }
				l.lock();
				device = d;
				openedRoute = r;
				failed = !d;
				cv.notify_all();
			}
			else if (held)		// 듣는 중에 이어폰을 꽂거나 블루투스가 끊기면 따라간다
			{
				if (cv.wait_for(l, RouteCheck) == std::cv_status::no_timeout) continue;
				if (device) stale = route() != openedRoute || dead();
				else if (route() != openedRoute) failed = false;
			}
			else if (device) cv.wait_until(l, quietAt);
			else cv.wait(l);
		}
	}

	SDL_AudioDeviceID Speaker::openDevice()
	{
		SDL_AudioSpec want{}, have{};
		want.freq = Rate;
		want.format = AUDIO_S16SYS;
		want.channels = 2;
		want.samples = DeviceSamples;
		want.callback = [](void* self, Uint8* out, int len) { ((Speaker*)self)->mix((int16_t*)out, len / 4); };
		want.userdata = this;
		{
			std::ifstream f("/etc/asound.conf");
			std::stringstream s;
			s << f.rdbuf();
			viaBlue = s.str().find("type bluealsa") != std::string::npos;
		}
		SDL_AudioDeviceID d = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
		if (d) SDL_PauseAudioDevice(d, 0);
		else if (!logged) SDL_Log("audio: %s", SDL_GetError());		// 누를 때마다 다시 여니 한 번만 적는다
		logged = !d;
		return d;
	}

	// SDL의 소리 스레드
	void Speaker::mix(int16_t* out, int frames)
	{
		memset(out, 0, frames * 4);
		std::lock_guard<std::mutex> l(mixLock);
		if (source && !cast) source->fill(out, frames);
		for (Voice& v : voices)
		{
			int n = (int)std::min<size_t>(frames, v.pcm->size() - v.at);
			for (int i = 0; i < n; i++)
			{
				int s = (int)std::lrintf((*v.pcm)[v.at + i] * v.gain);
				for (int k = 0; k < 2; k++) out[i * 2 + k] = (int16_t)std::max(-32768, std::min(32767, out[i * 2 + k] + s));
			}
			v.at += n;
		}
		voices.erase(std::remove_if(voices.begin(), voices.end(), [](const Voice& v) { return v.at >= v.pcm->size(); }), voices.end());
	}
}
