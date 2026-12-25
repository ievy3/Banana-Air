#include "airplay.h"
#include "speaker.h"
#include <SDL.h>
#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
extern "C"
{
#include <libavutil/channel_layout.h>
#include <libswresample/swresample.h>
}

namespace ba
{
	namespace
	{
		using Clock = std::chrono::steady_clock;
		constexpr int OutRate = 44100;		// 48 kHz is silent or slow on several speakers
		constexpr int Block = 1024;
		constexpr auto ConnectLimit = std::chrono::seconds(7), WriteLimit = std::chrono::seconds(3);

		int64_t unixMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

		// The running program. Ends it when it goes out of scope
		struct Sender
		{
			pid_t pid = -1;
			int pcm = -1, log = -1, cmd = -1;
			std::string fifo, rest;
			bool connected = false, flushed = false, ended = false, code = false;

			bool open(const AirPlayTarget& t, int volume)
			{
				fifo = "/tmp/banana-air-airplay." + std::to_string(getpid());
				unlink(fifo.c_str());
				int in[2], out[2];
				if (mkfifo(fifo.c_str(), 0600) || (cmd = ::open(fifo.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC)) < 0) return false;
				if (pipe2(in, O_CLOEXEC)) return false;
				if (pipe2(out, O_CLOEXEC)) { close(in[0]); close(in[1]); return false; }
				pcm = in[1];
				log = out[0];
				std::vector<std::string> args = {t.sender, "--cmdpipe", fifo, "--port", std::to_string(t.port), "--samplerate", std::to_string(OutRate), "--volume", std::to_string(volume),
					"--latency", std::to_string(std::min(3000, +t.LeadMs)), "--client-name", "Banana Air", "--txt", t.txt, t.host};
				std::vector<char*> argv;
				for (auto& a : args) argv.push_back(&a[0]);
				argv.push_back(nullptr);
				pid = fork();
				if (pid == 0)
				{
					prctl(PR_SET_PDEATHSIG, SIGTERM);		// it must not go on alone if the app dies
					dup2(in[0], 0);
					dup2(out[1], 1);
					dup2(out[1], 2);
					for (int i = 3; i < 1024; i++) close(i);
					signal(SIGPIPE, SIG_DFL);
					execv(argv[0], argv.data());
					_exit(127);
				}
				close(in[0]);
				close(out[1]);
				fcntl(pcm, F_SETFL, O_NONBLOCK);
				fcntl(log, F_SETFL, O_NONBLOCK);
				return pid > 0;
			}

			void say(const std::string& s) { if (write(cmd, s.data(), s.size()) < 0) SDL_Log("airplay: command not sent"); }

			void listen(int waitMs)
			{
				pollfd p{log, POLLIN, 0};
				if (ended || poll(&p, 1, waitMs) <= 0) return;
				char buf[4096];
				ssize_t n = read(log, buf, sizeof buf);
				if (n <= 0) { if (n == 0 || (errno != EAGAIN && errno != EINTR)) ended = true; return; }
				rest.append(buf, n);
				for (size_t e; (e = rest.find('\n')) != std::string::npos; rest.erase(0, e + 1))
				{
					std::string line = rest.substr(0, e);
					auto has = [&](const char* w) { return line.find(w) != std::string::npos; };
					if (has("[STATUS] connected")) connected = true;
					if (has("[STATUS] flushed")) flushed = true;
					if (has("code=auth_") || has("code=pairing_")) code = true;
					if (has("[STATUS] receiver_closed")) ended = true;
					// Everything but the running position and the addresses
					if (has("[ERROR]") || (has("[STATUS]") && !has("playing") && !has("cap") && !has("latency") && !has("detail"))) SDL_Log("airplay: %s", line.c_str());
				}
				if (rest.size() > 65536) rest.clear();
			}

			~Sender()
			{
				if (pcm >= 0) close(pcm);
				if (pid > 0)
				{
					int st;
					auto gone = [&](int ms) {
						for (auto until = Clock::now() + std::chrono::milliseconds(ms); Clock::now() < until; listen(10))
						{
							if (waitpid(pid, &st, WNOHANG) == pid) return true;
							if (ended) std::this_thread::sleep_for(std::chrono::milliseconds(10));
						}
						return false;
					};
					if (!gone(1500)) { kill(pid, SIGTERM); if (!gone(500)) { kill(pid, SIGKILL); waitpid(pid, &st, 0); } }
				}
				if (log >= 0) close(log);
				if (cmd >= 0) close(cmd);
				if (!fifo.empty()) unlink(fifo.c_str());
			}
		};
	}

	AirPlay::AirPlay(Pull p, std::function<void(CastErr)> l) : pull(std::move(p)), lost(std::move(l))
	{
		signal(SIGPIPE, SIG_IGN);
		thread = std::thread([this] { run(); });
	}

	AirPlay::~AirPlay()
	{
		{ std::lock_guard<std::mutex> l(m); quit = true; }
		cv.notify_all();
		thread.join();
	}

	void AirPlay::setTarget(const AirPlayTarget& t, bool now)
	{
		std::lock_guard<std::mutex> l(m);
		next = t;
		if (now) moved = true;
	}

	bool AirPlay::wanted()
	{
		std::lock_guard<std::mutex> l(m);
		return want;
	}

	void AirPlay::start()
	{
		{ std::lock_guard<std::mutex> l(m); again = want = true; }
		cv.notify_all();
	}

	void AirPlay::stop()
	{
		std::lock_guard<std::mutex> l(m);
		want = again = false;
	}

	bool AirPlay::halted()
	{
		std::lock_guard<std::mutex> l(m);
		return quit || !want || moved;
	}

	void AirPlay::run()
	{
		for (;;)
		{
			AirPlayTarget target;
			{
				std::unique_lock<std::mutex> l(m);
				cv.wait(l, [&] { return want || quit; });
				if (quit) return;
				again = moved = false;
				target = next;
			}
			why = CastErr::Lost;
			if (session(target)) continue;
			{
				std::lock_guard<std::mutex> l(m);
				if (moved) continue;		// another speaker was chosen meanwhile
				want = false;
			}
			SDL_Log("airplay: speaker lost, back to the handheld");
			lost(why);
		}
	}

	bool AirPlay::session(const AirPlayTarget& target)
	{
		auto level = [&] { return std::max(0, std::min(100, (int)volume)); };
		int sent = level();
		Sender s;
		if (!s.open(target, sent)) return halted();
		for (auto until = Clock::now() + ConnectLimit; !s.connected;)
		{
			if (halted()) { s.say("ACTION=STOP\n"); return true; }
			if (s.ended || Clock::now() > until) { if (s.code) why = CastErr::Code; return false; }
			s.listen(20);
		}

		AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
		SwrContext* raw = nullptr;
		if (swr_alloc_set_opts2(&raw, &stereo, AV_SAMPLE_FMT_S16, OutRate, &stereo, AV_SAMPLE_FMT_S16, Speaker::Rate, 0, nullptr) < 0) return false;
		struct Free { void operator()(SwrContext* c) const { swr_free(&c); } };
		std::unique_ptr<SwrContext, Free> swr(raw);
		if (swr_init(swr.get()) < 0) return false;

		int16_t in[Block * 2], out[Block * 2 + 64];
		Clock::time_point t0;
		int64_t frames = 0;
		auto begin = [&] {
			t0 = Clock::now();
			frames = 0;
			s.say("START_UNIX_MS=" + std::to_string(unixMs() + target.LeadMs) + "\nACTION=START\n");
		};
		begin();
		while (!halted())
		{
			if (s.ended) return false;
			if (int v = level(); v != sent) s.say("VOLUME=" + std::to_string(sent = v) + "\n");
			bool fresh;
			{ std::lock_guard<std::mutex> l(m); fresh = again; again = false; }
			auto due = t0 + std::chrono::microseconds(frames * 1000000 / Speaker::Rate);
			auto now = Clock::now();
			if (fresh || now - due > std::chrono::seconds(1))		// a new station, or this thread was held up
			{
				s.flushed = false;
				s.say("ACTION=FLUSH\n");
				for (auto until = now + WriteLimit; !s.flushed; s.listen(5))
					if (s.ended || Clock::now() > until) return halted();
				begin();
				continue;
			}
			if (now < due) { s.listen((int)std::min<int64_t>(20, std::chrono::duration_cast<std::chrono::milliseconds>(due - now).count() + 1)); continue; }

			memset(in, 0, sizeof in);
			pull(in, Block);
			frames += Block;
			uint8_t* o = (uint8_t*)out;
			const uint8_t* i = (const uint8_t*)in;
			int n = swr_convert(swr.get(), &o, Block + 32, &i, Block) * 4;
			for (auto until = Clock::now() + WriteLimit; n > 0;)
			{
				ssize_t w = write(s.pcm, o, n);
				if (w > 0) { o += w; n -= w; continue; }
				if (errno != EAGAIN && errno != EINTR) return halted();
				if (halted()) break;
				s.listen(5);
				if (s.ended || Clock::now() > until) return false;
			}
		}
		s.say("ACTION=STOP\n");
		return true;
	}
}
