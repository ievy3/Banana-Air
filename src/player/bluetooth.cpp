#include "bluetooth.h"
#include <SDL.h>
#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <deque>
#include <fcntl.h>
#include <fstream>
#include <functional>
#include <poll.h>
#include <sstream>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

namespace ba
{
	namespace
	{
		using Clock = std::chrono::steady_clock;
		using std::chrono::milliseconds;
		using std::chrono::seconds;

		std::string slurp(const std::string& path)
		{
			std::ifstream f(path);
			std::stringstream s;
			s << f.rdbuf();
			return s.str();
		}

		// Everything a script has started, also what "timeout" moved to a process group of its own
		void killSession(pid_t sid)
		{
			if (DIR* d = opendir("/proc"))
			{
				while (dirent* e = readdir(d))
				{
					pid_t pid = atoi(e->d_name);
					if (pid <= 0 || pid == sid) continue;
					std::string s = slurp("/proc/" + std::string(e->d_name) + "/stat");
					size_t at = s.rfind(')');
					int of = 0;
					if (at != std::string::npos && sscanf(s.c_str() + at + 1, " %*c %*d %*d %d", &of) == 1 && of == sid) kill(pid, SIGTERM);
				}
				closedir(d);
			}
			kill(sid, SIGTERM);
		}

		class Bluetooth : public IBluetooth
		{
		public:
			explicit Bluetooth(std::shared_ptr<Speaker> s) : speaker(std::move(s)), root(getenv("BANANA_AIR_SYS") ? getenv("BANANA_AIR_SYS") : ""),
				script(root + "/usr/libexec/banana/bluetooth"), able(access(script.c_str(), X_OK) == 0)
			{
				if (able) thread = std::thread([this] { run(); });
			}
			~Bluetooth() override
			{
				{ std::lock_guard<std::mutex> l(m); quit = true; }
				cv.notify_all();
				if (thread.joinable()) thread.join();
			}

			bool usable() const override { return able; }
			void look(bool on) override { set([&] { if (on && !looking) wantSearch = true; looking = on; }); }
			void search() override { set([&] { wantSearch = true; }); }
			void turnOn() override { set([&] { st.starting = true; jobs.push_back({Job::On, {}}); }); }
			void use(const BtDevice& d) override { set([&] { st.busy = d.mac; jobs.push_back({Job::Use, d}); }); }
			void stop() override
			{
				set([&] {
					if (st.busy.empty()) return;
					auto j = std::find_if(jobs.begin(), jobs.end(), [](const Job& x) { return x.what == Job::Use; });
					if (j == jobs.end()) { st.stopping = true; return; }
					jobs.erase(j);			// not begun yet
					st.busy.clear();
					events.push_back({BtErr::Stopped, ""});
				});
			}
			void setVolume(int percent) override { set([&] { wantVolume = st.volume = std::max(0, std::min(100, percent)); }); }
			void leave() override { set([&] { BtDevice d; d.mac = st.audio; jobs.push_back({Job::Leave, d}); }); }
			bool poll(BtState& s) override
			{
				std::lock_guard<std::mutex> l(m);
				if (st == told) return false;
				s = told = st;
				return true;
			}
			bool done(BtEvent& e) override
			{
				std::lock_guard<std::mutex> l(m);
				if (events.empty()) return false;
				e = events.front();
				events.pop_front();
				return true;
			}

		private:
			struct Job { enum What { None, On, Use, Leave } what = None; BtDevice d; };

			template<class F> void set(F f)
			{
				{ std::lock_guard<std::mutex> l(m); f(); }
				cv.notify_all();
			}

			// The answer of the script or another program. Stops waiting when the app ends; a search also ends for a job.
			// It gets its own session and none of our open files: Bluetooth's services, started by "up", must outlive the
			// app, whose process group BananaOS kills at the end, and must not keep the sound device or the screen open
			std::string ask(const std::string& program, std::vector<std::string> args, seconds most, bool search = false, int* code = nullptr, bool silent = false)
			{
				if (code) *code = -1;
				int p[2];
				if (pipe2(p, O_CLOEXEC) != 0) return "";
				std::vector<char*> argv{(char*)program.c_str()};
				for (auto& a : args) argv.push_back((char*)a.c_str());
				argv.push_back(nullptr);
				char path[] = "PATH=/usr/sbin:/usr/bin:/sbin:/bin", home[] = "HOME=/root";
				std::string where = "BANANA_AIR_SYS=" + root;		// for the stand-in script of the tests
				char* env[] = {path, home, root.empty() ? nullptr : (char*)where.c_str(), nullptr};
				pid_t pid = fork();
				if (pid == 0)		// only async-signal-safe calls: other threads may have held locks
				{
					setsid();
					sigset_t none;
					sigemptyset(&none);
					sigprocmask(SIG_SETMASK, &none, nullptr);
					for (int s : {SIGPIPE, SIGTERM, SIGINT, SIGHUP, SIGCONT}) signal(s, SIG_DFL);
					int null = open("/dev/null", O_RDWR);
					dup2(null, 0);
					dup2(silent ? null : p[1], 1);
					dup2(null, 2);
#ifdef SYS_close_range
					if (syscall(SYS_close_range, 3u, ~0u, 0u) != 0)
#endif
						for (int i = 3; i < 4096; i++) close(i);
					if (chdir("/") != 0) _exit(126);
					execve(program.c_str(), argv.data(), env);
					_exit(127);
				}
				close(p[1]);
				std::string out;
				if (pid < 0) { close(p[0]); return ""; }
				bool open = true;
				for (auto until = Clock::now() + most;;)
				{
					if (open)
					{
						pollfd f{p[0], POLLIN, 0};
						if (::poll(&f, 1, 100) > 0)
						{
							char b[4096];
							ssize_t n = read(p[0], b, sizeof b);
							if (n > 0) { if (out.size() < 1000000) out.append(b, n); }
							else if (n == 0 || errno != EINTR) open = false;
						}
					}
					else usleep(50000);
					int s = 0;
					if (!open || silent)
					{
						pid_t w = waitpid(pid, &s, WNOHANG);
						if (w == pid || (w < 0 && errno != EINTR)) { if (code && w == pid && WIFEXITED(s)) *code = WEXITSTATUS(s); break; }
					}
					glance();
					bool stop, given;
					{ std::lock_guard<std::mutex> l(m); given = joining && st.stopping && !quit; stop = given || quit || (search && (!jobs.empty() || !looking)); }
					if (!stop && Clock::now() < until) continue;
					// What changes pairings or connections is left to finish by itself
					if (search || given) { killSession(pid); waitpid(pid, &s, 0); out.clear(); }
					else late.push_back(pid);
					break;
				}
				close(p[0]);
				return out;
			}
			std::string tool(std::vector<std::string> args, seconds most, bool search = false, int* code = nullptr, bool silent = false) { return ask(script, std::move(args), most, search, code, silent); }

			// "OK" on the last line
			bool change(const char* verb, const std::string& mac, seconds most)
			{
				std::string out = tool({verb, mac}, most);
				while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
				return out == "OK" || (out.size() > 3 && out.compare(out.size() - 3, 3, "\nOK") == 0);
			}

			bool isOn() const
			{
				std::string v = settingOf(slurp(root + "/data/banana/settings.conf"), "bluetooth");
				return (v.empty() ? settingOf(slurp(root + "/etc/banana/settings.conf"), "bluetooth") : v) == "on";
			}
			// Written beside and renamed over, as BananaOS does it. A file that can't be read is left alone
			bool save(const char* value) const
			{
				std::string path = root + "/data/banana/settings.conf", next = path + ".banana-air", old;
				if (access(path.c_str(), F_OK) == 0 && (old = slurp(path)).empty()) return false;
				old = withSetting(old, "bluetooth", value);
				FILE* f = fopen(next.c_str(), "w");
				if (!f) return false;
				bool ok = fwrite(old.data(), 1, old.size(), f) == old.size();
				ok &= fflush(f) == 0 && fsync(fileno(f)) == 0;
				ok &= fclose(f) == 0;
				if (ok && rename(next.c_str(), path.c_str()) == 0) return true;
				unlink(next.c_str());
				return false;
			}

			std::string playing() const		// the address of the headphones that play, from BananaOS's note
			{
				std::string s = slurp(root + "/run/banana/bt/audio"), mac = s.substr(0, s.find(' '));
				return validMac(mac) ? mac : "";
			}
			void glance()
			{
				std::string mac = playing();
				std::lock_guard<std::mutex> l(m);
				if (mac != ready) { ready.clear(); speaker->setOwnVolume(false); st.volume = -1; }
				if (mac != st.audio) { st.audio = mac; st.audioName = mac.empty() ? "" : "Bluetooth"; }
				if (!mac.empty()) st.on = true;
				else speaker->setLag(0);
				for (auto& d : st.devices) if (!mac.empty() && d.mac == mac) st.audioName = d.name;
			}
			void take(const std::string& out)
			{
				auto v = parseBtDevices(out, silentAddresses(objects()));
				{ std::lock_guard<std::mutex> l(m); st.devices = v; }
				glance();
			}
			void list() { take(tool({"devices"}, seconds(20))); }

			void find()
			{
				set([&] { wantSearch = false; st.searching = true; });
				int code;
				tool({"up"}, seconds(40), false, &code, true);		// does nothing when it runs already
				list();
				std::string out = tool({"scan"}, seconds(30), true);
				if (out.compare(0, 5, "ERROR") != 0 && !out.empty()) take(out);
				set([&] { st.searching = false; });
			}

			void work(const Job& j)
			{
				if (j.what == Job::Leave)
				{
					if (validMac(j.d.mac)) change("disconnect", j.d.mac, seconds(20));
					list();
					return;
				}
				if (j.what == Job::On)
				{
					int code = -1;
					bool saved = save("on");
					if (saved) tool({"up"}, seconds(40), false, &code, true);
					if (saved && code > 0) save("off");
					set([&] {
						st.starting = false;
						st.on = code == 0;
						if (st.on) wantSearch = true;
						else events.push_back({BtErr::Off, ""});
					});
					return;
				}
				BtErr e = BtErr::None;
				if (playing() != j.d.mac)
				{
					joining = true;
					bool ok = j.d.paired ? j.d.connected || change("connect", j.d.mac, seconds(40)) : change("pair", j.d.mac, seconds(130));
					joining = false;
					bool ends;
					{ std::lock_guard<std::mutex> l(m); ends = quit; }
					if (ends) return;		// the script goes on by itself
					if (!ok) e = j.d.paired ? BtErr::Connect : BtErr::Pair;
					// Only once BananaOS has pointed the sound there. One that played before makes room
					else e = arrives(j.d.mac) ? BtErr::None : BtErr::NoSound;
				}
				bool given;
				{ std::lock_guard<std::mutex> l(m); given = st.stopping; }
				if (given && e != BtErr::None) e = BtErr::Stopped;
				if (e == BtErr::Pair || e == BtErr::Stopped) change("disconnect", j.d.mac, seconds(20));	// a refused one may stay linked, without sound
				list();
				set([&] { st.busy.clear(); st.stopping = false; events.push_back({e, j.d.name}); });
			}

			bool arrives(const std::string& mac)
			{
				std::string dropped;
				for (auto until = Clock::now() + seconds(8); Clock::now() < until;)
				{
					std::string now = playing();
					if (now == mac && slurp(root + "/run/banana/asound.conf").find(mac) != std::string::npos) return true;
					if (!now.empty() && now != mac && now != dropped) { dropped = now; change("disconnect", now, seconds(20)); }
					glance();
					std::unique_lock<std::mutex> l(m);
					if (cv.wait_for(l, milliseconds(200), [&] { return quit || st.stopping; })) return false;
				}
				return false;
			}

			std::string cli(std::vector<std::string> args, int* code = nullptr) { return ask(root + "/usr/bin/bluealsa-cli", std::move(args), seconds(5), false, code); }
			std::string pcm() const
			{
				std::string s = slurp(root + "/run/banana/bt/audio");
				size_t sp = s.find(' ');
				if (sp == std::string::npos) return "";
				s = s.substr(sp + 1);
				while (!s.empty() && s.back() <= ' ') s.pop_back();
				return s;
			}

			// How late the headphones play, for the picture, and their volume, which their own buttons change too.
			// bluez-alsa turns the signal down by itself at first. Where the headphones have a volume of their own, that
			// is used instead, starting from where it is, so that nothing gets loud by surprise
			void measure()
			{
				std::string mac = playing(), p = pcm();
				if (mac.empty() || p.empty()) return;
				std::string out = "\n" + cli({"info", p});
				size_t at = out.find("\nDelay: "), v = out.find("\nVolume: ");
				double ms = at == std::string::npos ? 0 : atof(out.c_str() + at + 8);
				speaker->setLag(ms > 0 && ms < 1000 ? ms / 1000 : 0);
				if (v == std::string::npos || (v = out.find_first_of("0123456789", v)) == std::string::npos) return;
				int level = atoi(out.c_str() + v);
				if (mac != ready) { if (mac != met) { met = mac; metAt = Clock::now(); } }
				bool soft = out.find("\nSoftVolume: true") != std::string::npos;
				if (soft)
				{
					int has = ownVolume(objects(), mac);
					if (has >= 0)
					{
						// Do not remove attenuation if the initial level could not be set on this device.
						int code;
						if (playing() != mac || pcm() != p) return;
						cli({"volume", p, std::to_string(has)}, &code);
						if (code != 0 || playing() != mac || pcm() != p) return;
						cli({"soft-volume", p, "off"}, &code);
						if (code != 0) return;
						level = has;
						soft = false;
					}
					else if (mac != ready && Clock::now() - metAt < seconds(4)) return;	// it may still say so
				}
				if (playing() != mac || pcm() != p) return;
				if (mac != ready) SDL_Log("bluetooth: volume %d of 127, %s", level, soft ? "by bluez-alsa" : "the device's own");
				ready = mac;
				speaker->setOwnVolume(true);
				std::lock_guard<std::mutex> l(m);
				if (wantVolume < 0 && Clock::now() - setAt > milliseconds(1500)) st.volume = (level * 100 + 63) / 127;
			}
			std::string objects() { return ask(root + "/usr/bin/dbus-send", {"--system", "--print-reply", "--dest=org.bluez", "/", "org.freedesktop.DBus.ObjectManager.GetManagedObjects"}, seconds(5)); }

			void run()
			{
				bool on = isOn();
				set([&] { st.on = on; });
				auto listed = Clock::now() - seconds(60), measured = listed, read = listed;
				for (;;)
				{
					while (!late.empty() && waitpid(late.front(), nullptr, WNOHANG) != 0) late.pop_front();
					glance();
					Job j;
					bool finds, lists, names;
					int volume;
					{
						std::unique_lock<std::mutex> l(m);
						cv.wait_for(l, milliseconds(500), [&] { return quit || !jobs.empty() || wantVolume >= 0 || (looking && wantSearch && st.on); });
						if (quit) return;
						volume = wantVolume;
						wantVolume = -1;
						if (volume >= 0) setAt = Clock::now();
						if (!jobs.empty()) { j = jobs.front(); jobs.pop_front(); }
						finds = looking && wantSearch && st.on;
						lists = looking && st.on && Clock::now() - listed > seconds(3);
						names = st.audioName == "Bluetooth" && Clock::now() - listed > seconds(3);
					}
					if (volume >= 0 && !ready.empty())
					{
						std::string p = pcm();
						if (!p.empty()) cli({"volume", p, std::to_string((volume * 127 + 50) / 100)});
					}
					if (j.what != Job::None) work(j);
					else if (finds) find();
					else if (lists || names) list();
					else
					{
						if (Clock::now() - read > seconds(3))		// Settings or the quick menu may have switched it
						{
							read = Clock::now();
							on = isOn();
							set([&] { if (jobs.empty()) { st.on = on; if (!on) st.devices.clear(); } });
						}
						if (Clock::now() - measured > (ready.empty() ? milliseconds(400) : milliseconds(2000)) && !playing().empty()) { measure(); measured = Clock::now(); }
						continue;
					}
					listed = Clock::now();
				}
			}

			std::shared_ptr<Speaker> speaker;
			const std::string root, script;
			const bool able;
			std::mutex m;
			std::condition_variable cv;
			BtState st, told;
			std::deque<Job> jobs;
			std::deque<BtEvent> events;
			std::deque<pid_t> late;			// only the thread uses it
			std::string ready, met;			// only the thread uses these: whose volume is in use, and who is new
			Clock::time_point metAt{}, setAt{};
			int wantVolume = -1;
			bool joining = false;			// only the thread uses it: what runs now may be given up
			bool quit = false, looking = false, wantSearch = false;
			std::thread thread;
		};

		class MockBluetooth : public IBluetooth		// fixed devices, for the screens
		{
		public:
			bool usable() const override { return true; }
			void look(bool on) override { if (on) search(); }
			void search() override { if (st.on) { st.searching = true; left = 40; } }
			void turnOn() override { st.on = true; search(); }
			void use(const BtDevice& d) override { st.busy = d.mac; left = 40; }
			void setVolume(int v) override { st.volume = v; }
			void stop() override { st.busy.clear(); left = 0; stopped = true; }
			void leave() override { st.audio = st.audioName = ""; for (auto& d : st.devices) d.connected = false; }
			bool poll(BtState& s) override
			{
				if (left && !--left)
				{
					st.searching = false;
					if (st.devices.empty()) st.devices = parseBtDevices("AA:BB:CC:DD:EE:01\t1\t0\taudio\tWH-1000XM4\nAA:BB:CC:DD:EE:02\t0\t0\tother\tBedroom speaker with a very long name\nAA:BB:CC:DD:EE:03\t0\t0\tother\t거실 스피커\n");
					for (auto& d : st.devices) if (d.mac == st.busy) { d.paired = d.connected = true; d.kind = "audio"; st.audio = d.mac; st.audioName = d.name; st.volume = 40; ok = true; }
					st.busy.clear();
				}
				if (st == told) return false;
				s = told = st;
				return true;
			}
			bool done(BtEvent& e) override { if (stopped) { stopped = false; e = {BtErr::Stopped, ""}; return true; } if (!ok) return false; ok = false; e = {BtErr::None, st.audioName}; return true; }
		private:
			BtState st, told;
			int left = 0;
			bool ok = false, stopped = false;
		};
	}

	std::unique_ptr<IBluetooth> makeBluetooth(std::shared_ptr<Speaker> s) { return std::unique_ptr<IBluetooth>(new Bluetooth(std::move(s))); }
	std::unique_ptr<IBluetooth> makeMockBluetooth() { return std::unique_ptr<IBluetooth>(new MockBluetooth); }
}
