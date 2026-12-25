#include "platform.h"
#include <climits>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ba
{
	static volatile sig_atomic_t gotCont = 0, gotTerm = 0;

	static std::string line(const std::string& p)
	{
		std::ifstream f(p);
		std::string s;
		std::getline(f, s);
		return s;
	}

	Platform::~Platform() { close(); }

	bool Platform::open(int w, int h)
	{
		struct sigaction sa{};
		sa.sa_handler = [](int) { gotCont = 1; };	// 절전 앞뒤로 bananad가 STOP과 CONT를 보낸다
		sa.sa_flags = SA_RESTART;
		sigaction(SIGCONT, &sa, nullptr);
		sa.sa_handler = [](int) { gotTerm = 1; };
		sigaction(SIGTERM, &sa, nullptr);
		sigaction(SIGINT, &sa, nullptr);
		sigaction(SIGHUP, &sa, nullptr);

		SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
		SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
		SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
		SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
		if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) < 0) { SDL_Log("SDL: %s", SDL_GetError()); return false; }
		if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) SDL_Log("audio: %s", SDL_GetError());
		kms = !strcmp(SDL_GetCurrentVideoDriver(), "KMSDRM");
		int n = SDL_GetNumVideoDisplays();
		if (kms && n >= 2)
		{
			// 위 패널의 커넥터 이름은 BananaOS가 BANANA_TOP으로 알려 준다(기본 DSI-2)
			const char* want = getenv("BANANA_TOP") ? getenv("BANANA_TOP") : "DSI-2";
			int t = 0;
			for (int i = 0; i < n; i++)
			{
				const char* name = SDL_GetDisplayName(i);
				SDL_Log("display %d: %s", i, name ? name : "?");
				if (name && strstr(name, want)) t = i;
			}
			if (const char* e = getenv("BANANA_AIR_TOP_DISPLAY")) t = atoi(e) == 1;	// 위아래가 뒤바뀐 기기에서 쓴다
			int b = t == 0 ? 1 : 0;
			top = SDL_CreateWindow("Banana Air", SDL_WINDOWPOS_UNDEFINED_DISPLAY(t), SDL_WINDOWPOS_UNDEFINED_DISPLAY(t), 640, 480, SDL_WINDOW_FULLSCREEN_DESKTOP);
			bottom = SDL_CreateWindow("Banana Air controls", SDL_WINDOWPOS_UNDEFINED_DISPLAY(b), SDL_WINDOWPOS_UNDEFINED_DISPLAY(b), 640, 480, SDL_WINDOW_FULLSCREEN_DESKTOP);
			SDL_ShowCursor(SDL_DISABLE);
		}
		else
		{
			if (kms) SDL_Log("only %d display", n);
			if (!w) { w = 640; h = 480; }
			top = SDL_CreateWindow("Banana Air (top)", 80, 40, w, h, 0);
			bottom = SDL_CreateWindow("Banana Air (bottom)", 80, 40 + h + 40, w, h, 0);
		}
		if (!top || !bottom) { SDL_Log("window: %s", SDL_GetError()); return false; }
		openTouch();
		openLid();
		return true;
	}

	void Platform::close()
	{
		panels(PanelsOff::None);
		if (touchFd >= 0) ::close(touchFd);
		touchFd = -1;
		for (int f : lidFds) ::close(f);
		lidFds.clear();
		if (bottom) SDL_DestroyWindow(bottom);
		if (top) SDL_DestroyWindow(top);
		top = bottom = nullptr;
		if (SDL_WasInit(0)) SDL_Quit();
	}

	// ---- 버튼

	Btn Platform::button(const SDL_Event& e, bool& down)
	{
		down = e.type == SDL_KEYDOWN || e.type == SDL_CONTROLLERBUTTONDOWN;
		if (e.type == SDL_CONTROLLERDEVICEADDED) SDL_GameControllerOpen(e.cdevice.which);
		if (e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_CONTROLLERBUTTONUP)
			switch (e.cbutton.button)
			{
			// SDL은 엑스박스 자리로 이름을 붙인다. 오른쪽 버튼이 기기의 A, 아래가 B다. X와 Y는 적힌 대로 온다
			case SDL_CONTROLLER_BUTTON_B: return Btn::A;
			case SDL_CONTROLLER_BUTTON_A: return Btn::B;
			case SDL_CONTROLLER_BUTTON_X: return Btn::X;
			case SDL_CONTROLLER_BUTTON_Y: return Btn::Y;
			case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return Btn::L;
			case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return Btn::R;
			case SDL_CONTROLLER_BUTTON_DPAD_UP: return Btn::Up;
			case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return Btn::Down;
			case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return Btn::Left;
			case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return Btn::Right;
			case SDL_CONTROLLER_BUTTON_START: return Btn::Start;
			case SDL_CONTROLLER_BUTTON_BACK: return Btn::Select;
			default: return Btn::None;
			}
		if ((e.type == SDL_KEYDOWN && !e.key.repeat) || e.type == SDL_KEYUP)
			switch (e.key.keysym.sym)
			{
			case SDLK_RETURN: case SDLK_a: return Btn::A;
			case SDLK_ESCAPE: case SDLK_BACKSPACE: case SDLK_b: return Btn::B;
			case SDLK_x: return Btn::X;
			case SDLK_y: return Btn::Y;
			case SDLK_q: case SDLK_l: return Btn::L;
			case SDLK_e: case SDLK_r: return Btn::R;
			case SDLK_UP: return Btn::Up;
			case SDLK_DOWN: return Btn::Down;
			case SDLK_LEFT: return Btn::Left;
			case SDLK_RIGHT: return Btn::Right;
			case SDLK_s: return Btn::Start;
			case SDLK_TAB: return Btn::Select;
			default: return Btn::None;
			}
		return Btn::None;
	}

	// ---- 터치

	static bool bit(const unsigned long* b, int n) { return b[n / (8 * sizeof(long))] >> (n % (8 * sizeof(long))) & 1; }

	void Platform::openTouch()
	{
		if (!kms) return;
		// 두 패널에 터치스크린이 하나씩 있다. SDL은 둘을 구별하지 못해서 아래 것을 sysfs 위치로 찾는다
		const char* want = getenv("BANANA_TOUCH") ? getenv("BANANA_TOUCH") : "fe5e0000.i2c";
		DIR* d = opendir("/dev/input");
		if (!d) return;
		while (dirent* e = readdir(d))
		{
			if (strncmp(e->d_name, "event", 5)) continue;
			char real[PATH_MAX];
			std::string link = std::string("/sys/class/input/") + e->d_name + "/device", dev = std::string("/dev/input/") + e->d_name;
			if (!realpath(link.c_str(), real) || !strstr(real, want)) continue;
			int f = ::open(dev.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
			if (f < 0) continue;
			unsigned long abs[ABS_MAX / (8 * sizeof(long)) + 1] = {};
			input_absinfo x{}, y{};
			if (ioctl(f, EVIOCGBIT(EV_ABS, sizeof abs), abs) < 0 || !bit(abs, ABS_MT_POSITION_X) || ioctl(f, EVIOCGABS(ABS_MT_POSITION_X), &x) < 0 ||
				ioctl(f, EVIOCGABS(ABS_MT_POSITION_Y), &y) < 0 || x.maximum <= x.minimum || y.maximum <= y.minimum)
			{
				::close(f);
				continue;
			}
			minX = x.minimum; maxX = x.maximum; minY = y.minimum; maxY = y.maximum;
			touchFd = f;
			SDL_Log("touch: %s, %d..%d x %d..%d", e->d_name, minX, maxX, minY, maxY);
			break;
		}
		closedir(d);
		if (touchFd < 0) SDL_Log("touch: %s not found, using SDL", want);
	}

	void Platform::pollTouch(std::vector<TouchEvent>& out)
	{
		if (touchFd < 0) return;
		input_event ev[64];
		ssize_t r;
		while ((r = read(touchFd, ev, sizeof ev)) > 0)
			for (size_t i = 0; i < r / sizeof *ev; i++)
			{
				const input_event& e = ev[i];
				if (e.type == EV_ABS && e.code == ABS_MT_SLOT) slot = e.value;
				else if (e.type == EV_ABS && slot == 0 && e.code == ABS_MT_POSITION_X) { rawX = e.value; moved = true; }
				else if (e.type == EV_ABS && slot == 0 && e.code == ABS_MT_POSITION_Y) { rawY = e.value; moved = true; }
				else if (e.type == EV_ABS && slot == 0 && e.code == ABS_MT_TRACKING_ID) rawDown = e.value >= 0;
				else if (e.type == EV_SYN && e.code == SYN_REPORT)
				{
					TouchEvent t{rawDown ? (wasDown ? Touch::Move : Touch::Down) : Touch::Up, (int)((int64_t)(rawX - minX) * 639 / (maxX - minX)), (int)((int64_t)(rawY - minY) * 479 / (maxY - minY))};
					if ((rawDown && (!wasDown || moved)) || (!rawDown && wasDown)) out.push_back(t);
					wasDown = rawDown;
					moved = false;
				}
			}
	}

	bool Platform::touch(const SDL_Event& e, TouchEvent& t)
	{
		if (touchFd >= 0) return false;
		if (e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP)
		{
			t = {e.type == SDL_FINGERDOWN ? Touch::Down : e.type == SDL_FINGERUP ? Touch::Up : Touch::Move, (int)(e.tfinger.x * 639), (int)(e.tfinger.y * 479)};
			return kms || e.tfinger.windowID == SDL_GetWindowID(bottom);
		}
		if (kms) return false;
		Uint32 id = SDL_GetWindowID(bottom);
		int w, h;
		SDL_GetWindowSize(bottom, &w, &h);
		if ((e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) && e.button.button == SDL_BUTTON_LEFT)
		{
			bool d = e.type == SDL_MOUSEBUTTONDOWN;
			if (d && e.button.windowID != id) return false;
			if (!d && !sdlDown) return false;
			sdlDown = d;
			t = {d ? Touch::Down : Touch::Up, e.button.x * 640 / w, e.button.y * 480 / h};
			return true;
		}
		if (e.type == SDL_MOUSEMOTION && sdlDown && e.motion.windowID == id)
		{
			t = {Touch::Move, e.motion.x * 640 / w, e.motion.y * 480 / h};
			return true;
		}
		return false;
	}

	// ---- 덮개와 절전

	void Platform::openLid()
	{
		if (!kms) return;
		DIR* d = opendir("/dev/input");
		if (!d) return;
		while (dirent* e = readdir(d))
		{
			if (strncmp(e->d_name, "event", 5)) continue;
			int f = ::open((std::string("/dev/input/") + e->d_name).c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
			if (f < 0) continue;
			unsigned long sw[SW_MAX / (8 * sizeof(long)) + 1] = {};
			if (ioctl(f, EVIOCGBIT(EV_SW, sizeof sw), sw) >= 0 && bit(sw, SW_LID)) lidFds.push_back(f);
			else ::close(f);
		}
		closedir(d);
	}

	bool Platform::woke()
	{
		bool r = gotCont;
		gotCont = 0;
		input_event ev[16];
		ssize_t n;
		for (int f : lidFds)
			while ((n = read(f, ev, sizeof ev)) > 0)
				for (size_t i = 0; i < n / sizeof *ev; i++) if (ev[i].type == EV_SW && ev[i].code == SW_LID && ev[i].value) r = true;
		return r;
	}

	// BlueZ turns the buttons into a keyboard named "... (AVRCP)", which comes and goes with the device
	MediaKey Platform::mediaKey(bool blue)
	{
		if (!kms) return MediaKey::None;
		if (mediaFd < 0 && blue && SDL_GetTicks() - mediaAt > 2000)
		{
			mediaAt = SDL_GetTicks();
			if (DIR* d = opendir("/sys/class/input"))
			{
				while (dirent* e = readdir(d))
				{
					if (strncmp(e->d_name, "event", 5) || mediaFd >= 0) continue;
					std::ifstream f(std::string("/sys/class/input/") + e->d_name + "/device/name");
					std::string name;
					std::getline(f, name);
					if (name.size() < 7 || name.compare(name.size() - 7, 7, "(AVRCP)")) continue;
					mediaFd = ::open((std::string("/dev/input/") + e->d_name).c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
					if (mediaFd >= 0) SDL_Log("media keys: %s", e->d_name);
				}
				closedir(d);
			}
		}
		if (mediaFd < 0) return MediaKey::None;
		input_event e;
		ssize_t n;
		while ((n = read(mediaFd, &e, sizeof e)) == sizeof e)
		{
			if (e.type != EV_KEY || e.value != 1) continue;
			SDL_Log("media key: %d", e.code);
			switch (e.code)
			{
			case KEY_PLAYCD: case KEY_PLAY: case KEY_PLAYPAUSE: return MediaKey::Play;
			case KEY_PAUSECD: case KEY_PAUSE: case KEY_STOPCD: case KEY_STOP: return MediaKey::Pause;
			case KEY_NEXTSONG: return MediaKey::Next;
			case KEY_PREVIOUSSONG: return MediaKey::Previous;
			}
		}
		if (n < 0 && errno != EAGAIN && errno != EINTR) { ::close(mediaFd); mediaFd = -1; }	// gone with the device
		return MediaKey::None;
	}

	bool Platform::terminated() { return gotTerm; }

	// ---- 상태 표시

	static const std::string& sysRoot()
	{
		static const std::string root = getenv("BANANA_AIR_SYS") ? getenv("BANANA_AIR_SYS") : "";	// 시험할 때 가짜 /sys, /proc, /run
		return root;
	}

	// 볼륨 버튼을 누를 때마다 bananad가 "volume 45"를 적은 새 파일로 바꾼다. 켤 때 이미 있던 것은 지난 일이라 건너뛴다
	int Platform::volumeKey()
	{
		static const std::string path = sysRoot() + "/run/banana/osd";
		struct stat s{};
		bool there = stat(path.c_str(), &s) == 0, first = !osdSeen;
		osdSeen = true;
		if (!there || ((int64_t)s.st_ino == osdFile && s.st_mtim.tv_sec == osdSec && s.st_mtim.tv_nsec == osdNsec)) return -1;
		osdFile = s.st_ino;
		osdSec = s.st_mtim.tv_sec;
		osdNsec = s.st_mtim.tv_nsec;
		int percent;
		return !first && sscanf(line(path).c_str(), "volume %d", &percent) == 1 ? std::max(0, std::min(100, percent)) : -1;
	}

	SysInfo Platform::info()
	{
		const std::string& root = sysRoot();
		int64_t now = SDL_GetTicks64();
		time_t t = time(nullptr);
		struct tm lt;
		localtime_r(&t, &lt);
		sys.hour = lt.tm_hour;
		sys.minute = lt.tm_min;
		if (now - sysAt < 5000) return sys;
		sysAt = now;
		sys.battery = -1;
		sys.charging = false;
		if (DIR* d = opendir((root + "/sys/class/power_supply").c_str()))
		{
			while (dirent* e = readdir(d))
			{
				if (e->d_name[0] == '.') continue;
				std::string p = root + "/sys/class/power_supply/" + e->d_name, cap = line(p + "/capacity");
				if (line(p + "/type") != "Battery") { if (line(p + "/online") == "1") sys.charging = true; continue; }
				if (sys.battery >= 0 || cap.empty()) continue;
				sys.battery = std::max(0, std::min(100, atoi(cap.c_str())));
				std::string st = line(p + "/status");
				if (st == "Charging" || st == "Full") sys.charging = true;
			}
			closedir(d);
		}
		// /proc/net/wireless: "wlan0: 0000   54.  -56.  -256 ..." 세 번째 값이 신호 세기(dBm)
		sys.wifi = access((root + "/sys/class/net/wlan0").c_str(), F_OK) == 0 ? 0 : kms ? 0 : -1;
		std::ifstream f(root + "/proc/net/wireless");
		std::string l;
		while (std::getline(f, l))
		{
			size_t c = l.find("wlan0:");
			float q = 0, dbm = 0;
			int st;
			if (c == std::string::npos || sscanf(l.c_str() + c + 6, "%x %f %f", &st, &q, &dbm) != 3) continue;
			sys.wifi = q <= 0 ? 0 : dbm >= -60 ? 3 : dbm >= -72 ? 2 : 1;
		}
		return sys;
	}

	// ---- 화면 끄기. 그림은 이미 검게 그렸고, 기기에서는 백라이트도 끈다

	void Platform::panels(PanelsOff off)
	{
		if (off == nowOff || !kms) { nowOff = off; return; }
		nowOff = off;
		std::string bl = line("/run/banana/backlight-bottom");	// bananad가 알려 주는 아래 패널의 백라이트
		if (bl.compare(0, 21, "/sys/class/backlight/")) return;
		auto put = [](const std::string& p, const std::string& v) { std::ofstream(p) << v << "\n"; };
		if (DIR* d = opendir("/sys/class/backlight"))
		{
			while (dirent* e = readdir(d))
			{
				if (e->d_name[0] == '.') continue;
				std::string p = std::string("/sys/class/backlight/") + e->d_name;
				bool dark = p == bl ? off != PanelsOff::None : off == PanelsOff::Both;
				put(p + "/bl_power", dark ? "4" : "0");
			}
			closedir(d);
		}
	}

	// ---- 폴더

	std::string Platform::dataFolder()
	{
		if (const char* e = getenv("BANANA_AIR_HOME")) if (*e) return e;
		struct stat s;
		if (!stat("/data/banana", &s) && S_ISDIR(s.st_mode)) return "/data/banana/air";	// BananaOS의 카드
		const char* h = getenv("HOME");
		return std::string(h ? h : ".") + "/banana/air";
	}

	std::string Platform::assetFolder()
	{
		if (const char* e = getenv("BANANA_AIR_ASSETS")) if (*e) return e;
		char p[PATH_MAX];
		ssize_t n = readlink("/proc/self/exe", p, sizeof p - 1);
		std::string s(p, n > 0 ? n : 0);
		s = s.substr(0, s.rfind('/'));		// bin
		return s.substr(0, s.rfind('/')) + "/share";
	}
}
