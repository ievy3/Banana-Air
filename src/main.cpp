// Banana Air: 두 화면을 여는 곳과 메인 루프.
#include "core/phone.h"
#include "platform/phone_server.h"
#include "platform/platform.h"
#include "player/bluetooth.h"
#include "player/outputs.h"
#include "ui/theme.h"
#include "ui/visualizer.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

using namespace ba;

namespace
{
	struct Options
	{
		bool mock = false, sync = false;
		int w = 0, h = 0;
		std::string script, shots = ".";
	};

	// 시험용 순서: "A,hold:Down:1200,wait:500,tap:320:200,px:500:300,drag:200:380:200:200,shot:이름,state,suspend"
	// tap과 drag는 640x480 기준, px는 창의 픽셀
	struct Script
	{
		std::vector<std::string> steps;
		size_t at = 0;
		int64_t next = 0;
		std::string shot;
		bool active() const { return !steps.empty(); }
	};

	// 시험도 진짜 입력과 같은 길(SDL 이벤트 → Platform → App)을 지나게 한다
	bool pushButton(const std::string& n, bool down)
	{
		static const std::pair<const char*, int> pad[] = {
			{"A", SDL_CONTROLLER_BUTTON_B}, {"B", SDL_CONTROLLER_BUTTON_A}, {"X", SDL_CONTROLLER_BUTTON_X}, {"Y", SDL_CONTROLLER_BUTTON_Y},
			{"L", SDL_CONTROLLER_BUTTON_LEFTSHOULDER}, {"R", SDL_CONTROLLER_BUTTON_RIGHTSHOULDER}, {"Up", SDL_CONTROLLER_BUTTON_DPAD_UP},
			{"Down", SDL_CONTROLLER_BUTTON_DPAD_DOWN}, {"Left", SDL_CONTROLLER_BUTTON_DPAD_LEFT}, {"Right", SDL_CONTROLLER_BUTTON_DPAD_RIGHT},
			{"Start", SDL_CONTROLLER_BUTTON_START}, {"Select", SDL_CONTROLLER_BUTTON_BACK}};
		for (auto& p : pad)
			if (n == p.first)
			{
				SDL_Event e{};
				e.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
				e.cbutton.button = p.second;
				SDL_PushEvent(&e);
				return true;
			}
		return false;
	}

	void pushMouse(SDL_Window* w, Uint32 type, int x, int y)	// 창의 픽셀 좌표
	{
		SDL_Event e{};
		e.type = type;
		if (type == SDL_MOUSEMOTION) { e.motion.windowID = SDL_GetWindowID(w); e.motion.x = x; e.motion.y = y; }
		else { e.button.windowID = SDL_GetWindowID(w); e.button.button = SDL_BUTTON_LEFT; e.button.x = x; e.button.y = y; }
		SDL_PushEvent(&e);
	}

	const char* stateName(PlayState s)
	{
		static const char* n[] = {"idle", "connecting", "playing", "waiting", "failed", "stopped"};
		return n[(int)s];
	}
}

int main(int argc, char** argv)
{
	Options opt;
	for (int i = 1; i < argc; i++)
	{
		std::string a = argv[i];
		auto next = [&] { return i + 1 < argc ? argv[++i] : ""; };
		if (a == "--mock") opt.mock = true;
		else if (a == "--sync") opt.sync = true;		// 화면이 밝아진 때와 소리가 난 때를 적는다
		else if (a == "--dir") setenv("BANANA_AIR_HOME", next(), 1);
		else if (a == "--size") sscanf(next(), "%dx%d", &opt.w, &opt.h);
		else if (a == "--script") opt.script = next();
		else if (a == "--shots") opt.shots = next();
		else
		{
			puts("banana-air [--mock] [--sync] [--dir FOLDER] [--size 640x480|1024x768] [--script STEPS] [--shots FOLDER]");
			return a == "--help" ? 0 : 2;
		}
	}
	setvbuf(stdout, nullptr, _IOLBF, 0);

	// Offscreen SDL still submits GPU jobs. On Panfrost, keep headless tests
	// off the device GPU while BananaOS owns the displays.
	const char* driver = getenv("SDL_VIDEODRIVER");
	if (!opt.script.empty() && driver && !SDL_strcasecmp(driver, "offscreen") && !access("/sys/module/panfrost", F_OK))
	{
		SDL_Log("Panfrost: using software panels for offscreen tests");
		setenv("SDL_VIDEODRIVER", "dummy", 1);
		setenv("SDL_RENDER_DRIVER", "software", 1);
		setenv("SDL_FRAMEBUFFER_ACCELERATION", "0", 1);
	}

	Platform plat;
	if (!plat.open(opt.w, opt.h)) return 1;
	int rc = 0;
	{
		std::string assets = Platform::assetFolder();
		Fonts fonts;
		if (!fonts.load(assets + "/fonts")) return 1;
		Canvas top(plat.top, fonts, plat.device()), bottom(plat.bottom, fonts, false);
		if (!top.ok() || !bottom.ok()) return 1;
		for (const char* s : {"16", "32", "64", "128", "256"}) for (Canvas* c : {&top, &bottom}) c->loadImage(std::string("icon") + s, assets + "/images/icon" + s + ".img");
		for (Canvas* c : {&top, &bottom}) if (!c->loadImage("modern", assets + "/images/modern.img", true)) return 1;
		for (int i = 0; i < ThemeCount; i++) { std::string n = std::string("radio-") + themeKey((ThemeId)i); top.loadImage(n, assets + "/images/" + n + ".img", theme((ThemeId)i).modern); }

		Storage storage(Platform::dataFolder());
		auto speaker = std::make_shared<Speaker>();
		const char* sender = getenv("BANANA_AIR_SENDER");
		std::unique_ptr<IOutputs> outputs = opt.mock ? makeMockOutputs() : makeOutputs(speaker, sender && *sender ? sender : assets + "/../bin/cliairplay");
		std::unique_ptr<IBluetooth> blue = opt.mock ? makeMockBluetooth() : makeBluetooth(speaker);
		Visualizer visuals(top.renderer(), speaker, assets + "/presets");
		std::unique_ptr<IScreenPlayer> player = opt.mock ? makeMockPlayer() : makeFfPlayer(findCaFile(), 720, speaker);
		std::unique_ptr<IFetcher> fetcher = opt.mock ? makeMockFetcher() : makeFetcher(findCaFile());
		std::unique_ptr<IUpdater> updater = opt.mock ? makeMockUpdater() : makeUpdater(findCaFile());
		App app(*player, storage, fetcher.get(), updater.get(), outputs.get(), blue.get());
		app.lookAtStart = opt.script.empty() || getenv("BANANA_AIR_UPDATE");	// 시험할 때마다 깃허브에 묻지 않게
		app.onCue = [&](Cue c, int volume) { speaker->play(c, volume); };
		if (visuals.ok()) app.onNextVisual = [&] { visuals.next(); };
		auto ticks = [] { return (int64_t)SDL_GetTicks64(); };
		// 목록의 주소와 이름은 적지 않는다. 0번은 새로 넣으려다 받지 못한 목록이다
		app.onList = [&](int id, Err e, int n) { int64_t t = ticks(); printf("%lld.%03lld list %d %s\n", (long long)(t / 1000), (long long)(t % 1000), id, n >= 0 ? ("channels=" + std::to_string(n)).c_str() : e == Err::None ? "nothing usable" : errKey(e)); };
		app.onUpdate = [&](const std::string& what) { int64_t t = ticks(); printf("%lld.%03lld update: %s\n", (long long)(t / 1000), (long long)(t % 1000), what.c_str()); };
		app.onOutput = [&](const std::string& what) { int64_t t = ticks(); printf("%lld.%03lld output: %s\n", (long long)(t / 1000), (long long)(t % 1000), what.c_str()); };
		app.start(ticks());
		bool accentEnabled = false;
		PhoneServer phone;
		PhonePage phonePage;
		// 휴대폰에서 안 된다고 할 때 어디까지 왔는지 알 수 있게 적는다. 주소와 일회용 번호는 적지 않는다
		const char* phoneState = nullptr;
		int phoneLines = 0, phoneAnswers = 0;
		auto phoneLog = [&](const char* what) { if (phoneLines++ < 300) { int64_t t = ticks(); printf("%lld.%03lld phone: %s\n", (long long)(t / 1000), (long long)(t % 1000), what); } };

		Script script;
		for (size_t p = 0; p < opt.script.size();)
		{
			size_t e = opt.script.find(',', p);
			if (e == std::string::npos) e = opt.script.size();
			std::string s = opt.script.substr(p, e - p);
			int a, b, c, d;
			char name[16];
			auto add = [&](const char* t, int x, int y) { script.steps.push_back(std::string(t) + ":" + std::to_string(x) + ":" + std::to_string(y)); };
			if (sscanf(s.c_str(), "drag:%d:%d:%d:%d", &a, &b, &c, &d) == 4)
			{
				add("down", a, b);
				for (int k = 1; k <= 10; k++) add("move", a + (c - a) * k / 10, b + (d - b) * k / 10);
				add("up", c, d);
			}
			else if (sscanf(s.c_str(), "hold:%15[A-Za-z]:%d", name, &a) == 2)
			{
				script.steps.push_back(std::string("press:") + name);
				script.steps.push_back("wait:" + std::to_string(a));
				script.steps.push_back(std::string("release:") + name);
			}
			else script.steps.push_back(s);
			p = e + 1;
		}
		script.next = ticks() + 200;

		unsigned drawnTop = 0, drawnBottom = 0;
		int64_t animAt = 0, frames = 0, slow = 0, drewTop = 0, drewBottom = 0;
		int minute = -1, wifi = -2, battery = -2;
		PlayState lastState = PlayState::Idle;
		Btn held = Btn::None;
		int64_t repeatAt = 0;
		// 기기의 KMSDRM은 켠 직후와 절전 뒤 처음 몇 장을 버린다. 그동안은 바뀐 것이 없어도 다시 그린다
		int64_t redrawUntil = ticks() + (plat.device() ? 8000 : 0), redrawAt = 0;
		int waitMs = 0;
		bool wasWhite = false, wasLoud = false;
		std::vector<TouchEvent> touches;
		while (!app.quitting() && !Platform::terminated())
		{
			SDL_Event e;
			bool got = SDL_WaitEventTimeout(&e, std::max(1, waitMs)) != 0;
			int64_t now = ticks();
			for (; got; got = SDL_PollEvent(&e) != 0)
			{
				if (e.type == SDL_QUIT || (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE)) { rc = -1; continue; }
				if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_EXPOSED) drawnTop = drawnBottom = 0;
				bool down;
				Btn b = plat.button(e, down);
				if (b != Btn::None && down)
				{
					app.button(b, now);
					bool arrow = b == Btn::Up || b == Btn::Down || b == Btn::Left || b == Btn::Right;
					held = arrow ? b : Btn::None;
					repeatAt = now + 380;
				}
				else if (b != Btn::None && b == held) held = Btn::None;
				TouchEvent t;
				if (plat.touch(e, t)) app.touch(t.type, t.x, t.y, now);
			}
			if (rc < 0) { rc = 0; break; }
			if (held != Btn::None && now >= repeatAt) { app.button(held, now, true); repeatAt = now + 90; }
			touches.clear();
			plat.pollTouch(touches);
			for (auto& t : touches) app.touch(t.type, t.x, t.y, now);
			int deviceVolume = plat.volumeKey();
			if (deviceVolume >= 0) app.showVolume(true, deviceVolume, now);
			MediaKey key = plat.mediaKey(!app.bluetooth().audio.empty());
			if (key != MediaKey::None) app.media(key, now);
			if (plat.woke())
			{
				app.suspend(now);
				speaker->release();
				held = Btn::None;
				redrawUntil = now + 8000;
			}

			if (script.active() && now >= script.next)
			{
				if (script.at >= script.steps.size()) break;
				std::string s = script.steps[script.at++];
				script.next = now + 120;
				int a, b, w, h;
				SDL_GetWindowSize(plat.bottom, &w, &h);
				auto mouse = [&](Uint32 type) { pushMouse(plat.bottom, type, a * w / 640, b * h / 480); };
				if (sscanf(s.c_str(), "wait:%d", &a) == 1) script.next = now + a;
				else if (sscanf(s.c_str(), "tap:%d:%d", &a, &b) == 2) { mouse(SDL_MOUSEBUTTONDOWN); mouse(SDL_MOUSEBUTTONUP); }
				else if (sscanf(s.c_str(), "px:%d:%d", &a, &b) == 2) { pushMouse(plat.bottom, SDL_MOUSEBUTTONDOWN, a, b); pushMouse(plat.bottom, SDL_MOUSEBUTTONUP, a, b); }
				else if (sscanf(s.c_str(), "down:%d:%d", &a, &b) == 2) { mouse(SDL_MOUSEBUTTONDOWN); script.next = now + 16; }
				else if (sscanf(s.c_str(), "move:%d:%d", &a, &b) == 2) { mouse(SDL_MOUSEMOTION); script.next = now + 16; }
				else if (sscanf(s.c_str(), "up:%d:%d", &a, &b) == 2) mouse(SDL_MOUSEBUTTONUP);
				else if (s.rfind("press:", 0) == 0) { pushButton(s.substr(6), true); script.next = now; }
				else if (s.rfind("release:", 0) == 0) pushButton(s.substr(8), false);
				else if (s.rfind("shot:", 0) == 0) script.shot = s.substr(5);
				else if (s == "suspend") app.suspend(now);
				else if (s == "state")
				{
					auto& v = app.volumeCard();
					std::string card = v.percent < 0 ? "-" : (v.device ? "device:" : "app:") + std::to_string(v.percent);
					printf("state %s ch=%s title=\"%s\" err=%s screen=%s cursor=%d tab=%d modal=%d fav=%d vol=%d menu=%d card=%s lang=%s theme=%s find=\"%s\" found=%d letter=%d sleep=%d off=%d fill=%d vfull=%d upd=%d phone=%s out=\"%s\" speakers=%d blue=%d frames=%lld slow=%lld top=%lld bottom=%lld\n", stateName(app.playback().state()), app.playback().channel().id.c_str(),
						app.playback().title().c_str(), errKey(app.playback().error()), app.screen() == Screen::List ? "list" : "player", app.cursor(), (int)app.tab(), (int)app.modal(), (int)app.state().favorites.size(), app.volume(), app.state().menuSounds, card.c_str(), langKey(app.state().lang), themeKey(app.state().theme), app.finder().text().c_str(), (int)app.finder().found().size(), app.letter(), app.sleepLeft(), (int)app.panelsOff(), (int)app.state().fill, (int)app.state().visualFull, (int)app.update(), app.phone().c_str(), app.hasOutput() ? app.outputName().c_str() : "-", (int)app.receivers().size(), (int)app.bluetooth().devices.size(), (long long)frames, (long long)slow, (long long)drewTop, (long long)drewBottom);
				}
				else if (pushButton(s, true)) pushButton(s, false);
				else { printf("unknown step: %s\n", s.c_str()); rc = 2; break; }
			}

			int frameWait = 100;
			bool fresh = player->pump(now, frameWait);
			if (opt.sync)
			{
				const Picture* p = player->picture();
				bool white = p && p->plane[0][p->pitch[0] * (p->h / 2) + p->w / 2] > 128, loud = player->level() > 0.5f;
				if (white && !wasWhite) printf("flash %lld\n", (long long)ticks());
				if (loud && !wasLoud) printf("beep %lld\n", (long long)ticks());
				wasWhite = white;
				wasLoud = loud;
			}
			// 채널 추가 화면을 닫으면 접속도 바로 끊는다
			if (app.modal() == Modal::Phone)
			{
				if (!phone.isOpen()) { phone.open(now); phonePage.reset(); phoneAnswers = 0; }
				phone.poll(now, [&](const HttpRequest& r) {
					HttpReply a = phonePage.answer(app, phone.code(), r, now);
					phoneLog(phonePage.last());
					phoneAnswers++;
					return a;
				}, [&](int status) { phoneLog("bad request"); return phonePage.refuse(status); });
				app.setPhone(phone.url());
				const char* s = !phone.isOpen() ? "could not open" : phone.visits() ? "phone connected" : phone.url().empty() ? "open, no network" : "open";
				if (s != phoneState) phoneLog(phoneState = s);
			}
			else if (phoneState)
			{
				// 접속한 수가 답한 수보다 많으면, 접속만 하고 요청이 다 오지 않은 것이다
				phone.close();
				phoneState = nullptr;
				phoneLog(("closed, connections " + std::to_string(phone.visits()) + ", answered " + std::to_string(phoneAnswers)).c_str());
			}
			app.tick(now);
			if (app.state().systemAccent != accentEnabled)
			{
				accentEnabled = app.state().systemAccent;
				useAccent(accentEnabled ? readAccent(settingsFile()) : Accent{});
			}
			if (app.panelsOff() != PanelsOff::None) held = Btn::None;	// 누르고 있던 방향키가 방금 꺼진 화면을 다시 켜지 않게
			const Playback& pb = app.playback();
			if (pb.state() != lastState)
			{
				// 기록에는 채널 ID와 오류 분류만 남긴다
				printf("%lld.%03lld %s %s%s%s\n", (long long)(now / 1000), (long long)(now % 1000), stateName(pb.state()), pb.channel().id.c_str(),
					pb.error() != Err::None ? " err=" : "", pb.error() != Err::None ? errKey(pb.error()) : "");
				lastState = pb.state();
			}
			plat.panels(app.panelsOff());

			SysInfo sys = plat.info();
			bool sysNew = sys.minute != minute || sys.wifi != wifi || sys.battery != battery;
			minute = sys.minute; wifi = sys.wifi; battery = sys.battery;
			bool again = now < redrawUntil && now >= redrawAt;
			if (again) redrawAt = now + 250;
			bool anim = topAnimates(app, now) && now >= animAt;
			if (anim) animAt = now + 80;
			bool dance = pb.state() == PlayState::Playing && app.state().visuals && pb.channel().kind == Kind::Radio && topAnimates(app, now);
			if (pb.channel().kind == Kind::TV) visuals.release();
			else visuals.run(dance, app.state().visualFull);
			if (app.onNextVisual && !visuals.ok())
			{
				app.onNextVisual = nullptr;
				speaker->listen(false);
				drawnTop = drawnBottom = 0;
			}
			bool danced = visuals.fresh();
			bool shot = !script.shot.empty(), active = pb.state() == PlayState::Connecting || pb.state() == PlayState::Waiting;
			if (fresh || danced || (anim && !(dance && visuals.ok())) || sysNew || again || shot || drawnTop != app.revision())
			{
				SDL_Rect part{};
				SDL_Texture* live = dance && visuals.ok() ? visuals.picture(part) : nullptr;
				top.setLive(live != nullptr, live, part);
				drawTop(top, app, *player, fresh, sys, now);
				if (shot) top.capture(opt.shots + "/" + script.shot + "-top.bmp");
				top.end();
				if (live) visuals.presented();
				drawnTop = app.revision();
				drewTop++;
				if (fresh) frames++;
			}
			if (again || shot || drawnBottom != app.revision() || (active && anim))
			{
				drawBottom(bottom, app, now);
				if (shot) bottom.capture(opt.shots + "/" + script.shot + "-bottom.bmp");
				bottom.end();
				drawnBottom = app.revision();
				drewBottom++;
			}
			script.shot.clear();
			int64_t took = ticks() - now;
			if (took > 50) slow++;

			waitMs = pb.state() == PlayState::Playing && pb.channel().kind == Kind::TV ? frameWait : plat.device() ? 12 : 16;
			waitMs = std::min(waitMs, plat.device() ? 12 : 16);
		}
		app.shutdown();
		if (app.restarting()) rc = 75;		// run.sh가 새 버전을 넣고 다시 켠다
		player->close();
		player.reset();
		speaker->close();		// 끊을 수 없는 연결이 아직 쥐고 있을 수 있어 지우지 않고 닫는다
	}
	plat.close();
	fflush(stdout);
	_exit(rc);	// 끊을 수 없는 이름 풀이에 걸린 스레드가 남아 있어도 바로 끝낸다
}
