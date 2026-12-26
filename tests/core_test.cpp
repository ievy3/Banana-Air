// 화면과 네트워크 없이 도는 시험. 시각은 직접 넘긴다. 괄호의 번호는 처음에 정한 검수표의 것이다.
#include "core/app.h"
#include "core/countries.h"
#include "core/json.h"
#include "core/phone.h"
#include "core/receiver.h"
#include "core/search.h"
#include "core/stream.h"
#include "core/text.h"
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

using namespace ba;

static int fails = 0, checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { fails++; printf("실패 %s:%d  %s\n", __func__, __LINE__, #x); } } while (0)
#define EQ(a, b) do { checks++; auto va = (a); decltype(va) vb = (b); if (!(va == vb)) { fails++; std::ostringstream o; o << va << " != " << vb; printf("실패 %s:%d  %s: %s\n", __func__, __LINE__, #a, o.str().c_str()); } } while (0)

struct FakePlayer : IPlayer
{
	std::vector<std::pair<uint64_t, std::string>> opened;
	std::string url;
	std::deque<PlayerEvent> q;
	int closed = 0, volume = -1;
	bool sounding = false;
	void open(uint64_t req, const Channel& c) override { opened.push_back({req, c.id}); url = c.url; sounding = false; }
	void close() override { closed++; sounding = false; }
	bool poll(PlayerEvent& e) override { if (q.empty()) return false; e = q.front(); q.pop_front(); return true; }
	void setVolume(int v) override { volume = v; }
	uint64_t last() const { return opened.back().first; }
	void push(PlayerEvent::Type t, uint64_t req, Err e = Err::None, std::string s = "") { q.push_back({t, req, e, s}); }
};

struct FakeFetcher : IFetcher
{
	std::string url;
	Work work;
	bool on = false;
	int started = 0, stopped = 0;
	size_t got = 0;
	std::deque<std::pair<Result, std::string>> q;
	void start(const std::string& u, size_t, Work w) override { url = u; work = std::move(w); on = true; started++; q.clear(); }
	bool poll(Result& r) override
	{
		if (!on || q.empty()) return false;
		on = false;
		r = q.front().first;
		if (r.err == Err::None && !r.tooBig && !r.binary) work(q.front().second);
		q.clear();
		return true;
	}
	size_t received() const override { return got; }
	void cancel() override { if (on) stopped++; on = false; }
	void answer(const std::string& text) { q.push_back({Result(), text}); }
	void fail(Err e) { Result r; r.err = e; q.push_back({r, ""}); }
};

struct FakeUpdater : IUpdater
{
	std::string kept;
	bool can = true, on = false;
	int looks = 0, fetches = 0, stops = 0, pct = 0;
	std::deque<Result> q;
	std::string installed() const override { return "0.1.1"; }
	bool usable() const override { return can; }
	std::string waiting() const override { return kept; }
	void look() override { looks++; on = true; q.clear(); }
	void fetch(const Release&) override { fetches++; on = true; q.clear(); pct = 0; }
	bool poll(Result& r) override { if (!on || q.empty()) return false; r = q.front(); q.clear(); on = false; return true; }
	int percent() const override { return pct; }
	void cancel() override { stops++; on = false; }
	void answer(UpErr why, const std::string& version = "", Err net = Err::None) { Result r; r.why = why; r.net = net; r.release.version = version; r.release.size = 20294412; q.push_back(r); }
};

static std::string tempDir()
{
	char t[] = "/tmp/banana-air-test-XXXXXX";
	return std::string(mkdtemp(t));
}
static void write(const std::string& p, const std::string& s) { std::ofstream(p, std::ios::binary) << s; }
static std::string read(const std::string& p) { std::string s; readFile(p, s); return s; }

static std::string list(const char* prefix, int n, int groups = 2)
{
	std::string s = "#EXTM3U\n";
	for (int i = 1; i <= n; i++)
		s += "#EXTINF:-1 tvg-id=\"" + std::string(prefix) + std::to_string(i) + "\" group-title=\"그룹" + std::to_string(i % groups) + "\"," + prefix + " 채널 " + std::to_string(i) + "\nhttps://example.invalid/" + prefix + std::to_string(i) + "\n";
	return s;
}

struct Fixture
{
	std::string dir = tempDir();
	Storage storage{dir + "/banana/air"};
	FakePlayer player;
	FakeFetcher net;
	FakeUpdater upd;
	std::unique_ptr<App> app;
	int64_t now = 1000;
	bool looking = false;
	Fixture(int tv = 10, int radio = 8)
	{
		storage.prepare();
		if (tv) write(storage.path("tv.m3u"), list("t", tv));
		if (radio) write(storage.path("radio.m3u"), list("r", radio));
		launch();
	}
	~Fixture() { std::string c = "rm -rf '" + dir + "'"; if (dir.find("/tmp/banana-air-test-") == 0 && system(c.c_str())) {} }
	void launch() { app.reset(new App(player, storage, &net, &upd)); app->lookAtStart = looking; app->start(now); }
	void press(std::initializer_list<Btn> bs) { for (Btn b : bs) { now += 50; app->button(b, now); } }
	void run(int ms) { for (int t = 0; t < ms; t += 50) { now += 50; app->tick(now); } }
	void playing() { player.push(PlayerEvent::FirstOutput, player.last()); run(50); }
	void progress(int ms) { for (int t = 0; t < ms; t += 250) { player.push(PlayerEvent::Progress, player.last()); run(250); } }
	void tapAt(int x, int y) { now += 50; app->touch(Touch::Down, x, y, now); now += 50; app->touch(Touch::Up, x, y, now); }
	void slipAt(Rect r, int dy)		// 누른 채 dy만큼 미끄러졌다가 뗀다
	{
		int x = r.x + r.w / 2, y = r.y + r.h / 2;
		app->touch(Touch::Down, x, y, now += 50);
		app->touch(Touch::Move, x + 3, y + dy, now += 16);
		app->touch(Touch::Up, x + 3, y + dy, now += 50);
	}
	void tapRow(int i, int x = 200) { tapAt(x, lay::ListY + i * lay::RowH + 20); }
	void tapRect(Rect r) { tapAt(r.x + r.w / 2, r.y + r.h / 2); }
	PlayState st() { return app->playback().state(); }
	std::string cursorId() { return app->rows().empty() ? "" : app->channels()[app->rows()[app->cursor()]].id; }
};

static void testM3u()
{
	// (02) BOM, CRLF, 한글, 이름의 쉼표, 중복 ID, 깨진 주소
	std::string t = "\xEF\xBB\xBF#EXTM3U\r\n\r\n# 메모\r\n"
		"#EXTINF:-1 tvg-id=\"news\" group-title=\"뉴스, 시사\",아침 뉴스, 날씨\r\nhttps://example.invalid/a.m3u8\r\n"
		"#EXTINF:-1 tvg-id=\"news\",다른 이름\r\nhttps://example.invalid/b.m3u8\r\n"
		"#EXTINF:-1,깨진 주소\r\nrtsp://example.invalid/c\r\n"
		"#EXTINF:-1,주소 없음\r\n"
		"#EXTINF:-1 tvg-id=x group-title=생활,따옴표 없음\r\nHTTP://example.invalid/d\r\n"
		"https://example.invalid/noinfo\r\n"
		"#EXTINF:-1,빈칸\r\nhttps://example.invalid/a b\r\n"
		"#EXTINF:-1,호스트 없음\r\nhttp:///x\r\n";
	ParseResult r = parseM3u(t, Kind::TV, "tv.m3u");
	EQ(r.channels.size(), (size_t)3);
	EQ(r.channels[0].name, std::string("아침 뉴스, 날씨"));
	EQ(r.channels[0].group, std::string("뉴스, 시사"));
	EQ(r.channels[0].id, std::string("tv:news"));
	EQ(r.channels[0].line, 5);
	EQ(r.channels[1].name, std::string("따옴표 없음"));
	EQ(r.channels[1].group, std::string("생활"));
	EQ(r.channels[2].label(), std::string("TV 03"));
	EQ(r.channels[2].group, std::string(""));
	EQ(r.channels[2].groupLabel(), std::string(tr(S::GroupOther)));
	CHECK(r.channels[2].id.rfind("tv:#", 0) == 0);
	EQ(r.duplicates, 1);
	EQ(r.errors, 4);
	EQ(r.issues[1].line, 9);
	CHECK(!r.failed);

	// 같은 주소를 두 번 적으면 중복, TV와 라디오의 같은 tvg-id는 다른 채널
	r = parseM3u("http://a.invalid/1\nhttp://a.invalid/1\n", Kind::Radio, "radio.m3u");
	EQ(r.channels.size(), (size_t)1);
	EQ(r.duplicates, 1);
	EQ(r.channels[0].label(), tr(S::AutoRadio, "01"));
	CHECK(channelId(Kind::TV, "a", "") != channelId(Kind::Radio, "a", ""));

	r = parseM3u("#EXTM3U\n#EXT-X-TARGETDURATION:6\n#EXTINF:6,\nseg1.ts\n", Kind::TV, "tv.m3u");
	CHECK(r.failed && r.channels.empty() && r.errors == 1);
	r = parseM3u("", Kind::TV, "tv.m3u");
	CHECK(!r.failed && r.channels.empty());
	r = parseM3u("not a url\n", Kind::TV, "tv.m3u");
	CHECK(r.failed);
	// CP949로 저장한 이름: 채널은 살리고 알린다
	r = parseM3u("#EXTINF:-1 tvg-id=\"k\",\xB9\xD9\xB3\xAA\nhttp://a.invalid/k\n", Kind::TV, "tv.m3u");
	EQ(r.channels.size(), (size_t)1);
	EQ(r.channels[0].label(), std::string("TV 01"));
	EQ(r.errors, 1);
	r = parseM3u("#EXTGRP:음악\n#EXTINF:-1,A\nhttp://a.invalid/1\n#EXTINF:-1,B\nhttp://a.invalid/2", Kind::Radio, "radio.m3u");
	EQ(r.channels[0].group, std::string("음악"));
	EQ(r.channels[1].group, std::string(""));
}

static void testTextJson()
{
	CHECK(validUtf8("바나나 FM"));
	CHECK(!validUtf8("\xB9\xD9"));
	CHECK(!validUtf8("\xED\xA0\x80"));
	CHECK(!validUtf8("끝이 잘림 \xEA\xB0"));
	Json j;
	CHECK(Json::parse("{\"a\":[1,true,\"\\uAC00\\n\"],\"b\":{}}", j));
	EQ(j["a"].a[2].s, std::string("가\n"));
	for (const char* bad : {"{", "{\"a\":}", "[1,]", "", "{\"a\":1} x", "\"\\ud800\""}) CHECK(!Json::parse(bad, j));
	State s;
	s.favorites = {"tv:a\"b", "radio:가"};
	s.recent = {"tv:1"};
	s.volume = 35;
	s.startTab = 2;
	s.theme = ThemeId::Wave;
	s.systemAccent = false;
	s.tabs[1] = {"radio:가", 7, "음악"};
	s.tabs[0].group = NoGroup;
	s.lang = Lang::Zh;
	State o;
	CHECK(State::fromJson(s.toJson(), o));
	EQ(o.toJson(), s.toJson());
	EQ(o.tabs[1].index, 7);
	CHECK(o.theme == ThemeId::Wave && !o.systemAccent);
	EQ(o.tabs[0].group, std::string(NoGroup));
	CHECK(o.lang == Lang::Zh);
	CHECK(!State::fromJson("{\"version\":2}", o));
	// 테마가 없던 버전의 파일과 모르는 테마는 기본 테마로 읽고 나머지 설정은 살린다
	for (const char* t : {"", ",\"theme\":\"neon\"", ",\"theme\":7"})
	{
		CHECK(State::fromJson(std::string("{\"version\":1,\"settings\":{\"volume\":35") + t + "}}", o));
		CHECK(o.theme == ThemeId::Night && o.volume == 35 && o.systemAccent);
	}
}

static void testFirstRun()
{
	// (01) 빈 카드, 한쪽만 있는 카드
	{
		Fixture f(0, 0);
		CHECK(f.app->emptyLibrary());
		struct stat sb;
		CHECK(stat(f.storage.dir.c_str(), &sb) == 0);
		f.press({Btn::X});
		CHECK(f.app->emptyLibrary() && !f.app->toast().empty());
		write(f.storage.path("tv.m3u"), list("t", 3));
		f.press({Btn::X});
		EQ(f.app->rows().size(), (size_t)3);
		f.press({Btn::A});
		EQ(f.player.opened.size(), (size_t)1);
	}
	{
		Fixture f(0, 4);
		CHECK(f.app->tab() == Tab::Radio);
		f.press({Btn::A});
		EQ(f.player.opened.back().second, std::string("radio:r1"));
	}
	{
		// 빈 카드로 한 번 켠 뒤 라디오만 넣은 경우: 다시 읽기와 다시 켜기 모두 라디오 탭을 연다
		Fixture f(0, 0);
		f.app->shutdown();
		write(f.storage.path("radio.m3u"), list("r", 2));
		f.press({Btn::X});
		CHECK(f.app->tab() == Tab::Radio);
		f.press({Btn::L});
		CHECK(f.app->tab() == Tab::TV);
		f.app->shutdown();
		f.launch();
		CHECK(f.app->tab() == Tab::Radio);
		EQ(f.app->rows().size(), (size_t)2);
	}
	{
		Fixture f(4, 0);
		CHECK(f.app->tab() == Tab::TV);
		CHECK(f.st() == PlayState::Idle);
		EQ(f.player.opened.size(), (size_t)0);
		f.press({Btn::Select});
		CHECK(f.app->screen() == Screen::List);
	}
}

static void testKeepPlaying()
{
	// (03) 탐색, 그룹, 별, 스크롤은 방송을 바꾸지 않는다
	Fixture f;
	f.press({Btn::A});
	CHECK(f.app->screen() == Screen::Player);
	f.playing();
	CHECK(f.st() == PlayState::Playing);
	f.press({Btn::Select, Btn::R});
	CHECK(f.app->tab() == Tab::Radio);
	f.press({Btn::Down, Btn::Down, Btn::X, Btn::Y, Btn::Down, Btn::A});
	CHECK(!f.app->group().empty());
	f.tapRow(0, lay::StarX + 20);	// 커서가 있는 r3이 아니라 r1의 별
	// 끌어서 스크롤한 뒤 손을 뗀다
	f.press({Btn::Y, Btn::Left, Btn::A});
	EQ(f.app->group(), std::string(""));
	f.now += 50;
	const int low = lay::ListY + lay::Rows * lay::RowH - 20;	// 배치가 바뀌어도 마지막 행 안
	f.app->touch(Touch::Down, 200, low, f.now);
	for (int y = low - 10; y > low - 180; y -= 20) { f.now += 16; f.app->touch(Touch::Move, 200, y, f.now); }
	f.app->touch(Touch::Up, 200, low - 170, f.now);
	f.run(2000);
	CHECK(f.app->scroll() > 0);
	CHECK((int)f.app->scroll() % lay::RowH == 0);
	// 눌렀다가 다른 행에서 뗀다
	f.now += 50;
	f.app->touch(Touch::Down, 200, lay::ListY + 18, f.now);
	f.app->touch(Touch::Move, 210, lay::ListY + 26, f.now + 20);
	f.app->touch(Touch::Up, 210, lay::ListY + lay::RowH + 10, f.now + 30);
	EQ(f.player.opened.size(), (size_t)1);
	EQ(f.app->playback().channel().id, std::string("tv:t1"));
	CHECK(f.st() == PlayState::Playing);
	EQ(f.app->state().favorites.size(), (size_t)2);
	// 이름을 누르면 그때 바뀐다
	f.tapRow(0);
	EQ(f.player.opened.size(), (size_t)2);
	CHECK(f.app->screen() == Screen::Player);
}

static void testListKeys()
{
	Fixture f(15, 3);
	f.press({Btn::Up});
	EQ(f.app->cursor(), 0);
	f.press({Btn::Right, Btn::Right});
	EQ(f.app->cursor(), 12);
	f.press({Btn::Right});
	EQ(f.app->cursor(), 14);
	f.press({Btn::Down});
	EQ(f.app->cursor(), 14);
	EQ((int)f.app->scroll(), 9 * lay::RowH);
	f.press({Btn::Left});
	EQ(f.app->cursor(), 8);
	// 탭마다 위치 유지, 순환
	f.press({Btn::R, Btn::Down, Btn::L});
	EQ(f.app->cursor(), 8);
	f.press({Btn::L});
	CHECK(f.app->tab() == Tab::Recent);
	f.press({Btn::R, Btn::R});
	EQ(f.app->cursor(), 1);
	f.press({Btn::Left, Btn::Left, Btn::Left});
	EQ(f.app->cursor(), 0);

	// 미끄러지는 목록을 손가락이나 버튼으로 멈추면, 커서도 보이는 행으로 온다. 보이지 않는 채널의 상세 정보를 열거나 지우지 않게
	for (int how = 0; how < 2; how++)
	{
		Fixture g(40, 0);
		g.app->touch(Touch::Down, 200, 380, g.now);
		for (int y = 360; y > 130; y -= 30) g.app->touch(Touch::Move, 200, y, g.now += 16);
		g.app->touch(Touch::Up, 200, 150, g.now += 10);
		g.run(200);
		CHECK(g.app->scroll() > 6 * lay::RowH);
		if (how) g.press({Btn::Start, Btn::Down, Btn::A});
		else { g.tapAt(200, 200); g.run(200); g.press({Btn::Start, Btn::Down, Btn::A}); }
		int top = (int)g.app->scroll() / lay::RowH;
		CHECK((int)g.app->scroll() % lay::RowH == 0 && g.app->cursor() >= top && g.app->cursor() < top + lay::Rows);
		CHECK(g.app->modal() == Modal::Detail && g.app->detail()->id == g.cursorId() && g.player.opened.empty());
	}
}

static void testChannelStep()
{
	// 재생 화면의 L/R은 방송을, 목록의 커서는 커서만 옮긴다
	Fixture f(5, 3);
	f.press({Btn::Y, Btn::Down, Btn::A});	// 그룹1: t1 t3 t5
	EQ(f.app->rows().size(), (size_t)3);
	f.press({Btn::Down, Btn::A});
	f.playing();
	EQ(f.app->orderIndex(), 1);
	EQ(f.app->orderCount(), 3);
	f.press({Btn::R});
	EQ(f.app->playback().channel().id, std::string("tv:t5"));
	EQ(f.cursorId(), std::string("tv:t3"));
	f.press({Btn::R});
	EQ(f.app->playback().channel().id, std::string("tv:t1"));
	f.press({Btn::L});
	EQ(f.app->playback().channel().id, std::string("tv:t5"));
	// 필터를 풀어도 재생을 시작한 순서를 쓴다
	f.press({Btn::Y, Btn::Left, Btn::A});
	EQ(f.app->rows().size(), (size_t)5);
	CHECK(f.app->screen() == Screen::List);
	f.press({Btn::Select, Btn::L});
	EQ(f.app->playback().channel().id, std::string("tv:t3"));
	// 목록에서 커서를 옮겨도 방송은 그대로
	size_t n = f.player.opened.size();
	f.press({Btn::Select, Btn::Down, Btn::Down, Btn::Right});
	EQ(f.player.opened.size(), n);
	// 돌아왔을 때 커서와 탭 유지
	std::string at = f.cursorId();
	f.playing();
	f.press({Btn::Select, Btn::B});
	EQ(f.cursorId(), at);
	CHECK(f.app->screen() == Screen::List);

	Fixture g(1, 0);
	g.press({Btn::A});
	CHECK(!g.app->canStep());
	size_t m = g.player.opened.size();
	g.press({Btn::R, Btn::L});
	EQ(g.player.opened.size(), m);
}

static void testSwitching()
{
	// (04) TV와 라디오를 빠르게 10회 바꾸고, 이전 요청의 늦은 응답을 섞는다
	Fixture f;
	for (int i = 0; i < 10; i++)
	{
		f.press({Btn::A});
		f.press({Btn::Select, i % 2 ? Btn::L : Btn::R});
	}
	f.press({Btn::A});
	EQ(f.player.opened.size(), (size_t)11);
	uint64_t last = f.player.last();
	for (auto& o : f.player.opened)
		if (o.first != last)
		{
			f.player.push(PlayerEvent::FirstOutput, o.first);
			f.player.push(PlayerEvent::Title, o.first, Err::None, "이전 방송의 곡");
			f.player.push(PlayerEvent::Error, o.first, Err::Network);
		}
	f.run(100);
	CHECK(f.st() == PlayState::Connecting);
	EQ(f.app->playback().title(), std::string(""));
	EQ(f.app->state().recent.size(), (size_t)0);
	f.playing();
	CHECK(f.st() == PlayState::Playing);
	EQ(f.app->state().recent.size(), (size_t)1);
	// 같은 방송을 다시 고르면 연결하지 않는다
	f.press({Btn::Select, Btn::A});
	EQ(f.player.opened.size(), (size_t)11);
	CHECK(f.app->screen() == Screen::Player);
}

static void testRetry()
{
	// (05) 재시도 간격과 횟수, 취소, 다른 방송 선택
	Fixture f;
	f.press({Btn::A});
	int64_t t0 = f.now;
	f.player.push(PlayerEvent::Error, f.player.last(), Err::Network);
	f.run(50);
	CHECK(f.st() == PlayState::Waiting);
	f.run(1900);
	EQ(f.player.opened.size(), (size_t)1);
	f.run(150);
	EQ(f.player.opened.size(), (size_t)2);
	CHECK(f.now - t0 < 2300);
	f.player.push(PlayerEvent::Error, f.player.last(), Err::Network);
	f.run(4900);
	EQ(f.player.opened.size(), (size_t)2);
	f.run(200);
	EQ(f.player.opened.size(), (size_t)3);
	// 세 번째는 응답이 없다: 12초 뒤 실패로 끝난다
	f.run(11800);
	CHECK(f.st() == PlayState::Connecting);
	f.run(300);
	CHECK(f.st() == PlayState::Failed);
	CHECK(f.app->playback().error() == Err::Timeout);
	f.run(20000);
	EQ(f.player.opened.size(), (size_t)3);
	EQ(std::string(f.app->primaryLabel()), std::string(tr(S::Retry)));

	// 재시도를 기다리다 취소하면 되살아나지 않는다. B 한 번은 취소, 다음 B가 목록
	f.press({Btn::A});
	f.player.push(PlayerEvent::Error, f.player.last(), Err::Network);
	f.run(500);
	CHECK(f.st() == PlayState::Waiting);
	size_t n = f.player.opened.size();
	f.press({Btn::B});
	CHECK(f.st() == PlayState::Stopped && f.app->screen() == Screen::Player);
	f.press({Btn::B});
	CHECK(f.app->screen() == Screen::List);
	f.run(20000);
	EQ(f.player.opened.size(), n);

	// 재시도를 기다리다 다른 방송을 고르면 새 방송만 연결한다
	f.press({Btn::A});
	f.player.push(PlayerEvent::Error, f.player.last(), Err::Network);
	f.run(500);
	f.press({Btn::Select, Btn::Down, Btn::A});
	f.playing();
	n = f.player.opened.size();
	f.progress(8000);
	EQ(f.player.opened.size(), n);
	EQ(f.app->playback().channel().id, std::string("tv:t2"));

	// 다시 해도 소용없는 오류는 반복하지 않는다
	for (Err e : {Err::Denied, Err::Unsupported, Err::NotFound, Err::BadAddress, Err::Tls})
	{
		f.press({Btn::R});
		n = f.player.opened.size();
		f.player.push(PlayerEvent::Error, f.player.last(), e);
		f.run(8000);
		CHECK(f.st() == PlayState::Failed);
		EQ(f.player.opened.size(), n);
	}
}

static void testStallAndStable()
{
	Fixture f;
	f.press({Btn::A});
	f.playing();
	f.progress(3000);
	f.run(9600);	// 마지막 출력에서 9.85초
	CHECK(f.st() == PlayState::Playing);
	f.run(400);
	CHECK(f.st() == PlayState::Waiting);
	CHECK(f.app->playback().error() == Err::Stalled);
	f.run(2100);
	f.playing();
	EQ(f.app->playback().retry(), 1);
	f.progress(29000);
	EQ(f.app->playback().retry(), 1);
	f.progress(2000);
	EQ(f.app->playback().retry(), 0);
}

static void testPersistence()
{
	// (06) 순서를 바꾸고 다시 실행해도 ID로 복원하고, 소리를 내지 않는다
	Fixture f(10, 8);
	f.press({Btn::Down, Btn::Down, Btn::X, Btn::A});
	f.playing();
	f.press({Btn::Right, Btn::Select, Btn::Down});
	EQ(f.player.volume, 65);
	f.app->shutdown();
	size_t n = f.player.opened.size();
	std::string rev = "#EXTM3U\n";
	for (int i = 10; i >= 1; i--) rev += "#EXTINF:-1 tvg-id=\"t" + std::to_string(i) + "\",새 이름 " + std::to_string(i) + "\nhttps://example.invalid/new" + std::to_string(i) + "\n";
	write(f.storage.path("tv.m3u"), rev);
	f.launch();
	EQ(f.player.opened.size(), n);
	EQ(f.cursorId(), std::string("tv:t4"));
	EQ(f.app->cursor(), 6);
	CHECK(f.app->favorite("tv:t3"));
	EQ(f.player.volume, 65);
	CHECK(f.st() == PlayState::Stopped);
	EQ(f.app->playback().channel().name, std::string("새 이름 3"));
	EQ(std::string(f.app->primaryLabel()), std::string(tr(S::WatchAgain)));
	f.press({Btn::Select, Btn::A});
	EQ(f.player.opened.size(), n + 1);
	// 저장 파일에 주소가 없다
	CHECK(read(f.storage.path("state.json")).find("example.invalid") == std::string::npos);

	// 손상된 상태 파일은 남기고 기본값으로
	f.app->shutdown();
	write(f.storage.path("state.json"), "{\"version\":1, \"favor");
	f.launch();
	EQ(f.app->state().favorites.size(), (size_t)0);
	EQ(read(f.storage.path("state.broken-1.json")), std::string("{\"version\":1, \"favor"));
}

static void testReload()
{
	Fixture f(6, 3);
	f.press({Btn::Down, Btn::Down, Btn::A});
	f.playing();
	f.press({Btn::Select});
	auto reload = [&] { f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::A}); };
	// 전체가 잘못된 파일: 목록과 재생 유지
	write(f.storage.path("tv.m3u"), "깨진 파일\n");
	reload();
	EQ(f.app->rows().size(), (size_t)6);
	CHECK(f.app->modal() == Modal::Report);
	f.press({Btn::B});
	CHECK(f.st() == PlayState::Playing);
	// 재생 중인 채널이 사라짐: 재생은 유지, 순서에서는 빠짐
	write(f.storage.path("tv.m3u"), "#EXTINF:-1 tvg-id=\"t1\",하나\nhttps://example.invalid/1\n#EXTINF:-1 tvg-id=\"t4\",넷\nhttps://example.invalid/4\n");
	reload();
	EQ(f.app->rows().size(), (size_t)2);
	CHECK(f.st() == PlayState::Playing);
	EQ(f.app->playback().channel().id, std::string("tv:t3"));
	EQ(f.app->orderIndex(), -1);
	EQ(f.app->orderCount(), 2);
	f.press({Btn::Select, Btn::R});
	EQ(f.app->playback().channel().id, std::string("tv:t4"));
	// 두 파일이 모두 없어지면(카드 문제) 유지
	f.press({Btn::Select});
	unlink(f.storage.path("tv.m3u").c_str());
	unlink(f.storage.path("radio.m3u").c_str());
	reload();
	EQ(f.app->rows().size(), (size_t)2);
}

static void testFavoritesRecent()
{
	Fixture f(30, 5);
	for (int i = 0; i < 25; i++)
	{
		f.press({Btn::A});
		f.playing();
		f.press({Btn::Select, Btn::Down});
	}
	EQ(f.app->state().recent.size(), RecentMax);
	EQ(f.app->state().recent[0], std::string("tv:t25"));
	f.press({Btn::X, Btn::R, Btn::X, Btn::R});
	CHECK(f.app->tab() == Tab::Favorites);
	EQ(f.app->rows().size(), (size_t)2);	// TV와 라디오가 섞인다
	f.press({Btn::X});
	EQ(f.app->rows().size(), (size_t)1);
	f.press({Btn::X});
	EQ(f.app->rows().size(), (size_t)0);
	f.press({Btn::A, Btn::X, Btn::Down});
	f.press({Btn::R});
	EQ(f.app->rows().size(), RecentMax);
	// 실패한 방송은 최근에 들어가지 않는다
	f.press({Btn::R, Btn::Right, Btn::A});
	std::string id = f.app->playback().channel().id;
	f.player.push(PlayerEvent::Error, f.player.last(), Err::Denied);
	f.run(100);
	CHECK(f.app->state().recent[0] == "tv:t25" || id == "tv:t25");
}

static void testMenusAndExit()
{
	// (08) 버튼만으로, 터치만으로
	Fixture f(10, 3);
	f.press({Btn::Start, Btn::Down, Btn::A});
	CHECK(f.app->modal() == Modal::Detail && f.app->detail()->id == "tv:t1");
	f.press({Btn::B, Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A});
	CHECK(f.app->modal() == Modal::Settings);
	f.press({Btn::A, Btn::Down, Btn::Right});
	EQ(f.app->state().startTab, 0);
	f.press({Btn::Left, Btn::Left});
	EQ(f.app->state().startTab, 3);
	f.press({Btn::B, Btn::Down, Btn::A, Btn::Down, Btn::Down, Btn::A});
	CHECK(!f.app->state().waves);
	f.press({Btn::B});
	CHECK(f.app->modal() == Modal::Settings && f.app->modalCursor() == App::DisplayRow);
	f.press({Btn::B, Btn::B});
	CHECK(f.app->modal() == Modal::Exit);
	f.press({Btn::A});	// 초점은 취소
	CHECK(!f.app->quitting() && f.app->modal() == Modal::None);
	for (Btn close : {Btn::A, Btn::B})
	{
		f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::Down, Btn::Down, Btn::Down, Btn::Right, Btn::Left});
		CHECK(f.app->modal() == Modal::Settings && f.app->modalCursor() == App::AboutRow);
		f.press({Btn::A, Btn::Down, Btn::Down, Btn::Down});
		CHECK(f.app->modal() == Modal::About && f.app->modalCursor() == App::CreditsItem);
		f.press({Btn::A});
		CHECK(f.app->modal() == Modal::Credits);
		f.press({Btn::Up, Btn::Down, Btn::Left, Btn::Right, Btn::X, Btn::Y, Btn::L, Btn::R, Btn::Select, Btn::Start});
		CHECK(f.app->modal() == Modal::Credits);
		f.press({close});		// 연 창으로 하나씩 돌아간다
		CHECK(f.app->modal() == Modal::About && f.app->modalCursor() == App::CreditsItem);
		f.press({Btn::B});
		CHECK(f.app->modal() == Modal::Settings && f.app->modalCursor() == App::AboutRow);
		f.press({Btn::B});
		CHECK(f.app->modal() == Modal::None && f.app->screen() == Screen::List);
	}
	f.press({Btn::B, Btn::Right, Btn::A});
	CHECK(f.app->quitting());

	Fixture g(10, 3);
	g.tapRow(2);
	EQ(g.player.opened.back().second, std::string("tv:t3"));
	g.playing();
	g.tapRect(lay::key(4));		// 다음
	EQ(g.player.opened.back().second, std::string("tv:t4"));
	g.playing();
	g.tapRect(lay::key(0));		// 이전
	g.playing();
	g.tapRect(lay::key(6));		// 즐겨찾기
	CHECK(g.app->favorite("tv:t3"));
	g.tapAt(lay::volume.x + (lay::volume.w + 3) / 4, lay::volume.y + 10);
	EQ(g.player.volume, 25);
	g.tapRect(lay::key(2));		// 정지
	CHECK(g.st() == PlayState::Stopped);
	g.tapRect(lay::key(5));		// 목록
	CHECK(g.app->screen() == Screen::List);
	g.tapRect(lay::tab(1));
	CHECK(g.app->tab() == Tab::Radio);
	g.tapRect(lay::tabKey(0));
	CHECK(g.app->tab() == Tab::TV);
	g.tapRect(lay::groupBox);
	CHECK(g.app->modal() == Modal::Groups);
	g.tapRect(lay::modalRow(1));
	EQ(g.app->rows().size(), (size_t)5);
	g.tapRect(lay::control(3));
	CHECK(g.app->modal() == Modal::Menu);
	EQ((int)g.app->modalItems().size(), lay::ModalRows);		// 메뉴와 설정은 밀지 않고 한눈에 보인다
	g.tapRect(lay::modalRow(4));
	EQ(g.app->modalCount(), (int)std::size(App::SettingsPages));
	CHECK(g.app->modalCount() <= lay::ModalRows);
	g.tapRect(lay::modalRow(App::AboutRow));
	CHECK(g.app->modal() == Modal::About);
	g.tapRect(lay::modalRow(App::CreditsItem));
	CHECK(g.app->modal() == Modal::Credits);
	g.tapRect(lay::modalRow(3));		// 읽기만 하는 화면이라 눌러도 그대로
	CHECK(g.app->modal() == Modal::Credits);
	for (Modal m : {Modal::About, Modal::Settings, Modal::None})
	{
		g.tapRect(lay::modalClose());
		CHECK(g.app->modal() == m);
	}
	g.tapRect(lay::control(3));
	g.tapRect(lay::modalRow(6));
	CHECK(g.app->modal() == Modal::Exit);
	g.tapRect(lay::confirm(0));
	CHECK(!g.app->quitting());
	g.tapRect(lay::nowBar);
	g.tapRect(lay::foot(2));
	g.tapRect(lay::confirm(1));
	CHECK(g.app->quitting());
}

static void testUpdate()
{
	// 릴리스 안내: 이 앱의 설치 ZIP이 제대로 적힌 것만 받는다
	const std::string files = "https://github.com/ievy3/Banana-Air/releases/download/", sum(64, 'a');
	auto json = [&](const std::string& tag, const std::string& name, const std::string& url, const std::string& size, const std::string& digest, const std::string& more = "") {
		return "{\"tag_name\":\"" + tag + "\",\"body\":\"\\uc0c8 \\\"x\\\"\"" + more + ",\"assets\":[{\"name\":\"ffmpeg-7.1.3.tar.xz\",\"size\":5},{\"name\":\"" + name + "\",\"size\":" + size +
			",\"digest\":" + digest + ",\"browser_download_url\":\"" + url + "\"}]}";
	};
	const std::string zip = "Banana-Air-v0.1.2-rgds.zip", url = files + "v0.1.2/" + zip, good = "\"sha256:" + sum + "\"";
	Release r;
	CHECK(parseRelease(json("v0.1.2", zip, url, "20294412", good), files, r));
	CHECK(r.version == "0.1.2" && r.url == url && r.size == 20294412 && r.sha256 == sum);
	Release none;
	for (auto& bad : {json("v0.1.2", zip, "https://example.invalid/" + zip, "5", good), json("v0.1.2", zip, "http" + url.substr(5), "5", good), json("v0.1.2", zip, url, "0", good), json("v0.1.2", zip, url, "999999999", good),
		json("v0.1.2", zip, url, "5", "null"), json("v0.1.2", zip, url, "5", "\"sha256:abc\""), json("v0.1.2", zip, url, "5", "\"md5:" + sum + "\""), json("v0.1.3", zip, url, "5", good), json("../1", zip, url, "5", good),
		json("v0.1.2-beta", zip, url, "5", good), json("v", zip, url, "5", good), json("v0.1.2", zip, url, "5", good, ",\"draft\":true"), json("v0.1.2", zip, url, "5", good, ",\"prerelease\":true"), std::string("{}"), std::string("<html>"), std::string()})
		CHECK(!parseRelease(bad, files, none) && none.version.empty());
	CHECK(compareVersions("0.1.10", "0.1.9") > 0 && compareVersions("0.1.0", "0.1.0") == 0 && compareVersions("0.0.18", "0.1.0") < 0 && compareVersions("0.1", "0.1.0") == 0 && compareVersions("1.0", "0.9.9") > 0);

	// 켜고 6초 뒤에 한 번 묻는다. 새것이면 목록에서 한 번 알리고, 받기는 고를 때만 한다
	Fixture f(10, 3);
	f.looking = true;
	f.launch();
	f.run(5900);
	EQ(f.upd.looks, 0);
	f.run(200);
	EQ(f.upd.looks, 1);
	f.press({Btn::A});		// 재생 화면에 있는 동안에는 알리지 않는다
	f.playing();
	f.upd.answer(UpErr::None, "0.1.2");
	f.run(1000);
	CHECK(f.app->update() == Upd::Found && f.app->toast().empty());
	f.press({Btn::Select});
	f.run(100);
	EQ(f.app->toast(), tr(S::UpdNews, "0.1.2"));
	f.run(7000);
	CHECK(f.app->toast().empty() && f.upd.fetches == 0 && f.st() != PlayState::Stopped);
	auto about = [&] { f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::A, Btn::Right, Btn::Left, Btn::B, Btn::B}); f.press({Btn::Start}); f.tapRect(lay::modalRow(4)); f.tapRect(lay::modalRow(App::AboutRow)); CHECK(f.app->modal() == Modal::About); };
	auto item = [&] { return f.app->modalItems()[App::UpdateItem]; };
	about();
	EQ(item(), std::string("Download 0.1.2"));
	EQ(f.app->updateNote(), tr(S::UpdFoundNote, "20"));

	// 받기: 비율이 바뀔 때만 다시 그리고, 그만둘 수 있고, 다 받아도 저절로 다시 켜지 않는다
	f.press({Btn::A});
	CHECK(f.app->update() == Upd::Loading && f.upd.fetches == 1);
	unsigned rev = f.app->revision();
	f.upd.pct = 45;
	f.app->tick(f.now += 50);
	CHECK(f.app->revision() != rev && item() == "Stop downloading\t45%");
	f.press({Btn::A});
	CHECK(f.app->update() == Upd::Found && f.upd.stops == 1);
	f.press({Btn::A});
	f.upd.answer(UpErr::Net, "", Err::Network);
	f.run(50);
	CHECK(f.app->update() == Upd::Failed && item() == "Retry" && f.app->updateNote() == tr(S::UpdNet));
	f.press({Btn::A});		// 끊긴 것은 바로 다시 받고, 깨진 것은 새로 확인한다
	CHECK(f.app->update() == Upd::Loading && f.upd.fetches == 3);
	f.upd.answer(UpErr::Damaged);
	f.run(50);
	CHECK(f.app->update() == Upd::Failed && f.app->updateNote() == tr(S::UpdDamaged));
	f.press({Btn::A});
	CHECK(f.app->update() == Upd::Looking && f.upd.looks == 2);
	f.press({Btn::A, Btn::A});
	EQ(f.upd.looks, 2);
	f.upd.answer(UpErr::None, "0.1.2");
	f.run(50);
	f.press({Btn::A, Btn::B, Btn::B});
	f.upd.answer(UpErr::None);
	f.run(100);
	CHECK(f.app->update() == Upd::Ready && !f.app->quitting() && f.app->toast() == tr(S::UpdReadySay));
	about();
	EQ(item(), std::string("Restart now"));
	f.press({Btn::A});
	CHECK(f.app->quitting() && f.app->restarting());

	// 켤 때 확인하기를 끄면 묻지 않고, 저장된다. 저절로 본 것이 실패하면 조용히 넘어간다
	f.launch();
	f.run(6100);
	f.upd.answer(UpErr::Net, "", Err::Network);
	f.run(100);
	CHECK(f.app->update() == Upd::Idle && f.app->toast().empty());
	about();
	f.press({Btn::A});
	f.upd.answer(UpErr::None, "0.1.0");		// 깃허브의 것이 더 옛것
	f.run(50);
	CHECK(f.app->update() == Upd::Latest && f.app->updateNote() == tr(S::UpdLatest));
	for (auto& c : {std::make_pair(UpErr::Nothing, S::UpdNothing), std::make_pair(UpErr::Space, S::UpdSpace)})
	{
		f.press({Btn::A});
		f.upd.answer(c.first);
		f.run(50);
		EQ(f.app->updateNote(), std::string(tr(c.second)));
	}
	f.press({Btn::A});
	f.upd.answer(UpErr::Net, "", Err::Denied);
	f.run(50);
	EQ(f.app->updateNote(), std::string(tr(S::UpdBusy)));
	f.press({Btn::Down, Btn::Right});
	CHECK(!f.app->state().updates);
	f.app->shutdown();
	int looks = f.upd.looks;
	f.launch();
	f.run(10000);
	CHECK(f.upd.looks == looks && !f.app->state().updates && !f.app->restarting());

	// 이미 받아 둔 것이 있거나, 스스로 바꿀 수 없는 곳에 있는 앱
	f.upd.kept = "0.1.2";
	f.launch();
	CHECK(f.app->update() == Upd::Ready && f.app->release().version == "0.1.2");
	f.upd.kept.clear();
	f.upd.can = false;
	f.launch();
	about();
	f.press({Btn::A});
	CHECK(f.app->update() == Upd::Off && f.upd.looks == looks && f.app->updateNote() == tr(S::UpdOff));
}

static void testLanguage()
{
	// 표: 세 언어 모두 문구가 있고 채울 자리가 같다
	CHECK(tabName(0) == S::TabTv && tabName(1) == S::TabRadio && tabName(2) == S::TabFavorites && tabName(3) == S::TabRecent);
	for (int i = 0; i < (int)S::Count; i++)
	{
		std::string marks[LangCount];
		for (int l = 0; l < LangCount; l++)
		{
			setLang((Lang)l);
			std::string s = tr((S)i);
			CHECK(!s.empty() && validUtf8(s) && trim(s) == s);
			for (const char* m : {"{0}", "{1}"}) if (s.find(m) != std::string::npos) marks[l] += m;
			CHECK(tr((S)i, "", "").find('{') == std::string::npos);
		}
		CHECK(marks[0] == marks[1] && marks[0] == marks[2]);
	}
	EQ(tr(S::Loaded, "{1}", "5").find("{1}") != std::string::npos, true);	// 채운 값은 다시 풀지 않는다

	// 처음에는 영어. 설정의 첫 줄에서 바꾸면 바로 바뀌고 방송은 그대로다
	Fixture f(0, 0);
	write(f.storage.path("tv.m3u"), "#EXTINF:-1 tvg-id=\"a\" group-title=\"News\",A\nhttp://a.invalid/1\nhttp://a.invalid/2\n#EXTINF:-1 group-title=\"其他\",C\nhttp://a.invalid/3\n");
	f.launch();
	CHECK(f.app->state().lang == Lang::En && lang() == Lang::En);
	EQ(f.app->groups().size(), (size_t)4);		// 전체, News, 기타(그룹 없음), 其他
	EQ(f.app->groups()[2].name, std::string("Other"));
	EQ(f.app->channels()[1].label(), std::string("TV 02"));
	f.press({Btn::Y, Btn::Down, Btn::Down, Btn::A});
	EQ(f.app->rows().size(), (size_t)1);
	EQ(f.app->group(), std::string(NoGroup));
	f.press({Btn::A});
	f.playing();
	size_t opened = f.player.opened.size();
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::A});
	CHECK(f.app->modal() == Modal::General);
	EQ(f.app->modalItems()[0], std::string("Language\tEnglish"));
	unsigned rev = f.app->revision();
	f.press({Btn::A});
	CHECK(lang() == Lang::Zh && f.app->revision() != rev);
	EQ(f.app->modalItems()[0].substr(f.app->modalItems()[0].find('\t') + 1), std::string("简体中文"));
	CHECK(f.st() == PlayState::Playing && f.player.opened.size() == opened);
	// 중국어의 '기타'와 같은 이름의 그룹은 한 줄로 합치고, 고른 그룹은 유지한다
	EQ(f.app->groups().size(), (size_t)3);
	EQ(f.app->groupName(), std::string("其他"));
	EQ(f.app->rows().size(), (size_t)2);
	f.press({Btn::Right});
	CHECK(lang() == Lang::Ko);
	EQ(std::string(f.app->primaryLabel()), std::string("정지"));
	EQ(f.app->groupName(), std::string("기타"));
	EQ(f.app->rows().size(), (size_t)1);
	f.press({Btn::Right});
	CHECK(lang() == Lang::En);
	f.press({Btn::Left});
	CHECK(lang() == Lang::Ko);
	f.app->shutdown();
	CHECK(read(f.storage.path("state.json")).find("\"language\": \"ko\"") != std::string::npos);
	setLang(Lang::En);
	f.launch();
	CHECK(lang() == Lang::Ko && f.st() == PlayState::Stopped);
	EQ(f.app->rows().size(), (size_t)1);

	// 0.0.1의 상태 파일(언어 없음)과 모르는 언어는 영어
	std::string js = read(f.storage.path("state.json"));
	size_t at = js.find("\"ko\"");
	write(f.storage.path("state.json"), js.substr(0, at) + "\"xx\"" + js.substr(at + 4));
	f.launch();
	CHECK(lang() == Lang::En && f.app->state().last == "tv:" + f.app->channels()[1].id.substr(3));
	State old;
	CHECK(State::fromJson("{\"version\":1,\"tabs\":{\"tv\":{\"id\":\"\",\"index\":0,\"group\":\"기타\"}},\"settings\":{\"volume\":40}}", old));
	EQ(old.tabs[0].group, std::string(NoGroup));
	CHECK(old.lang == Lang::En && old.volume == 40);

	// 채널이 없어도 터치만으로 언어를 바꿀 수 있다
	Fixture g(0, 0);
	g.tapRect(lay::empty(3));
	CHECK(g.app->modal() == Modal::Menu);
	g.tapRect(lay::modalRow(4));
	g.tapRect(lay::modalRow(App::GeneralRow));
	g.tapRect(lay::modalRow(0));
	CHECK(lang() == Lang::Zh);
	g.tapRect(lay::modalClose());
	g.tapRect(lay::modalClose());
	g.tapRect(lay::empty(2));
	CHECK(g.app->modal() == Modal::Exit);
	setLang(Lang::En);
}

static HttpRequest post(const std::string& path, const std::vector<std::pair<std::string, std::string>>& fields)
{
	HttpRequest r;
	r.method = "POST";
	r.path = path;
	r.type = "multipart/form-data; boundary=----Edge7x";
	for (auto& f : fields)
		r.body += "------Edge7x\r\nContent-Disposition: form-data; name=\"" + f.first + "\"" + (f.first == "file" ? "; filename=\"my name=\\\"list.m3u\"\r\nContent-Type: audio/x-mpegurl" : "") + "\r\n\r\n" + f.second + "\r\n";
	r.body += "------Edge7x--\r\n";
	return r;
}

static void testHttp()
{
	auto read = [](const std::string& s, size_t step) {
		HttpReader r;
		for (size_t i = 0; i < s.size() && r.state() == HttpReader::More; i += step) r.feed(s.data() + i, std::min(step, s.size() - i));
		return r;
	};
	std::string body = "a\r\n\r\nb", head = "POST /abc/add?x=1 HTTP/1.1\r\nHost: 1.2.3.4:8090\r\ncontent-TYPE:  text/x \r\nContent-Length: 6\r\n\r\n";
	for (size_t step : {1, 2, 3, 7, 1000})
	{
		HttpReader r = read(head + body, step);
		CHECK(r.state() == HttpReader::Done);
		EQ(r.request().method + r.request().path, std::string("POST/abc/add"));
		EQ(r.request().type, std::string("text/x"));
		EQ(r.request().body, body);
	}
	CHECK(read("GET / HTTP/1.1\r\n\r\n", 5).state() == HttpReader::Done);
	auto bad = [&](const std::string& s) { HttpReader r = read(s, 100); return r.state() == HttpReader::Failed ? r.error() : 0; };
	EQ(bad("hello\r\n\r\n"), 400);
	EQ(bad("\x16\x03\x01\x02"), 400);		// https로 연 경우 바로 거절한다
	EQ(bad("GET /\r\nA: b c HTTP/1.1\r\n\r\n"), 400);
	EQ(bad("GET / HTTP/1.1\r\nno colon\r\n\r\n"), 400);
	EQ(bad("POST / HTTP/1.1\r\n\r\n"), 400);
	EQ(bad("POST / HTTP/1.1\r\nContent-Length: -1\r\n\r\n"), 400);
	EQ(bad("POST / HTTP/1.1\r\nContent-Length: 1\r\nContent-Length: 2\r\n\r\n"), 400);
	EQ(bad("POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n"), 400);
	EQ(bad("POST / HTTP/1.1\r\nContent-Length: 4194305\r\n\r\n"), 413);
	EQ(bad("POST / HTTP/1.1\r\nContent-Length: 99999999999999999999999\r\n\r\n"), 413);
	EQ(bad("GET / HTTP/1.1\r\nA: " + std::string(20000, 'x')), 400);
	HttpReader e = read("POST / HTTP/1.1\r\nExpect: 100-Continue\r\nContent-Length: 3\r\n\r\n", 100);
	CHECK(e.takeContinue() && !e.takeContinue() && e.state() == HttpReader::More);
	CHECK(e.feed("abcdef", 6) == HttpReader::Done && e.request().body == "abc");

	auto f = formFields(post("/", {{"kind", "radio"}, {"text", ""}, {"file", "#EXTM3U\r\n\r\nhttp://a.invalid\r\n"}, {"kind", "tv"}}));
	EQ(f["kind"], std::string("radio"));
	EQ(f["file"], std::string("#EXTM3U\r\n\r\nhttp://a.invalid\r\n"));
	CHECK(f.count("text") && f["text"].empty());
	HttpRequest r = post("/", {{"a", "b"}});
	r.type = "multipart/form-data; boundary=\"----Edge7x\"";
	EQ(formFields(r)["a"], std::string("b"));
	for (size_t n = 0; n < r.body.size(); n++) { HttpRequest c = r; c.body.resize(n); formFields(c); }		// 잘린 본문
	for (const char* t : {"", "text/plain", "multipart/form-data", "multipart/form-data; boundary=", "multipart/form-data; boundary=\"", "multipart/form-data; boundary=zz"})
	{
		r.type = t;
		CHECK(formFields(r).empty());
	}
	EQ(htmlText("<a href=\"x\">'&"), std::string("&lt;a href=&quot;x&quot;&gt;&#39;&amp;"));
	HttpReply rep;
	rep.status = 303;
	rep.location = "/abc";
	CHECK(rep.bytes().find("HTTP/1.1 303 See Other\r\nLocation: /abc\r\n") == 0 && rep.bytes().find("default-src 'none'") != std::string::npos);
}

static void testPhone()
{
	// 적은 줄을 다시 읽으면 같은 채널
	for (const char* tvg : {"", "a.b"})
	{
		Channel c;
		c.kind = Kind::Radio;
		c.name = "바나나, \"FM\"\r\nhttp://evil.invalid/";
		c.group = "음악\"\n#EXTM3U";
		c.url = "http://a.invalid/x?y=1,2";
		c.id = channelId(c.kind, tvg, c.url);
		ParseResult p = parseM3u("#EXTM3U\n" + m3uEntry(c), Kind::Radio, "f");
		CHECK(p.channels.size() == 1 && p.issues.empty());
		CHECK(p.channels[0].id == c.id && p.channels[0].name == c.name && p.channels[0].group == c.group && p.channels[0].url == c.url);
		EQ(c.name, std::string("바나나, \"FM\"  http://evil.invalid/"));
	}
	// 목록 글 고치기: 다른 줄과 줄바꿈은 그대로 둔다
	const std::string text = "\xEF\xBB\xBF#EXTM3U\r\n# memo\r\n#EXTGRP:G\n#EXTINF:-1 tvg-id=\"a\",A\n# in\nhttp://a.invalid/a\r#EXTINF:-1 tvg-id=\"b\",B\nhttp://a.invalid/b\n#EXTINF:-1 tvg-id=\"a\",A2\nhttp://a.invalid/a2";
	EQ(editEntries(text, Kind::TV, {{"tv:b", ""}}), text.substr(0, text.find("#EXTINF:-1 tvg-id=\"b\"")) + "#EXTINF:-1 tvg-id=\"a\",A2\nhttp://a.invalid/a2");
	EQ(editEntries(text, Kind::TV, {{"tv:a", ""}}), std::string("\xEF\xBB\xBF#EXTM3U\r\n# memo\r\n#EXTINF:-1 tvg-id=\"b\",B\nhttp://a.invalid/b\n"));	// 되살아나지 않는다
	EQ(editEntries(text, Kind::TV, {{"tv:a", "X\n"}, {"tv:b", "Y\n"}}), std::string("\xEF\xBB\xBF#EXTM3U\r\n# memo\r\nX\nY\n#EXTINF:-1 tvg-id=\"a\",A2\nhttp://a.invalid/a2"));
	EQ(editEntries(text, Kind::TV, {{"tv:none", ""}}), text);
	EQ(editEntries("", Kind::TV, {{"tv:a", ""}}), std::string());
	// 무작위 목록: 고르지 않은 채널은 ID, 이름, 그룹, 주소, 순서가 그대로여야 한다
	unsigned seed = 7;
	auto rnd = [&](unsigned n) { seed = seed * 1103515245u + 12345u; return (seed >> 16) % n; };
	for (int round = 0; round < 3000; round++)
	{
		std::string t = rnd(4) ? "" : "\xEF\xBB\xBF";
		static const char* const ends[] = {"\n", "\r\n", "\r"};
		for (int i = rnd(14); i >= 0; i--)
		{
			std::string n = std::to_string(rnd(6));
			switch (rnd(8))
			{
			case 0: t += "#EXTINF:-1 tvg-id=\"" + n + "\" group-title=\"g" + n + "\",N" + n; break;
			case 1: t += "#EXTINF:-1,M" + n; break;
			case 2: t += "#EXTGRP:G" + n; break;
			case 3: t += "# " + n; break;
			case 4: break;
			case 5: t += "rtsp://bad/" + n; break;
			default: t += "http://h/" + n;
			}
			t += i || rnd(2) ? ends[rnd(3)] : "";
		}
		ParseResult was = parseM3u(t, Kind::TV, "");
		if (was.channels.empty()) continue;
		Channel pick = was.channels[rnd((unsigned)was.channels.size())];
		auto same = [](const Channel& a, const Channel& b) { return a.id == b.id && a.name == b.name && a.group == b.group && a.url == b.url; };
		std::vector<Channel> want;
		for (auto& c : was.channels) if (c.id != pick.id) want.push_back(c);
		ParseResult got = parseM3u(editEntries(t, Kind::TV, {{pick.id, ""}}), Kind::TV, "");
		CHECK(got.channels.size() == want.size() && std::equal(want.begin(), want.end(), got.channels.begin(), same));
		Channel next = pick;
		next.name = "New";
		next.url = "http://new/" + std::to_string(round);
		if (pick.id == channelId(Kind::TV, "", pick.url)) continue;		// 주소로 만든 ID는 주소와 함께 바뀐다
		std::string entry = m3uEntry(next);
		for (auto& c : was.channels) if (c.id == pick.id) c = next;
		got = parseM3u(editEntries(t, Kind::TV, {{pick.id, entry}}), Kind::TV, "");
		CHECK(got.channels.size() == was.channels.size() && std::equal(was.channels.begin(), was.channels.end(), got.channels.begin(), same));
	}

	Fixture f(3, 0);
	std::string mine = read(f.storage.path("tv.m3u"));
	f.press({Btn::Down, Btn::A});
	f.playing();
	f.press({Btn::B});
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::A, Btn::A});
	CHECK(f.app->modal() == Modal::Phone && f.st() == PlayState::Playing);
	PhonePage page;
	const std::string code = "abcd2345";
	auto go = [&](const HttpRequest& r) { f.now += 50; return page.answer(*f.app, code, r, f.now); };
	auto get = [&](const std::string& path) { HttpRequest r; r.method = "GET"; r.path = path; return go(r); };
	auto has = [](const HttpReply& r, const std::string& s) { return r.body.find(s) != std::string::npos; };

	// 번호가 틀리면 아무것도 하지 않는다
	for (const char* p : {"/", "", "/abcd234", "/abcd23456", "/ABCD2345", "/abcd2346/add"}) CHECK(get(p).status == 404 && !has(get(p), code));
	EQ(go(post("/abcd2346/add", {{"kind", "tv"}, {"url", "http://p.invalid/1"}})).status, 404);
	EQ(page.answer(*f.app, "", post("//add", {{"url", "http://p.invalid/1"}}), f.now).status, 404);
	EQ(f.app->channels().size(), (size_t)3);
	CHECK(get("/abcd2345").status == 200 && has(get("/abcd2345"), "/abcd2345/add") && !has(get("/abcd2345"), "/delete"));
	// 카드에 있던 채널도 보이지만 지우기와 주소는 없다
	CHECK(has(get("/abcd2345"), "Already on the SD card (3)") && has(get("/abcd2345"), "<li>t 채널 1<small>TV · 그룹1</small></li>") && !has(get("/abcd2345"), "example.invalid"));
	EQ(get("/abcd2345/add").status, 303);
	HttpRequest put = post("/abcd2345/add", {{"url", "http://p.invalid/1"}});
	put.method = "PUT";
	EQ(go(put).status, 405);

	// 하나 추가. 재생과 커서는 그대로
	HttpReply r = go(post("/abcd2345/add", {{"kind", "radio"}, {"url", " http://p.invalid/fm "}, {"name", "<b>Hi</b>"}, {"group", "Mine"}}));
	CHECK(r.status == 303 && r.location == "/abcd2345");
	EQ(f.app->channels().size(), (size_t)4);
	const Channel* c = f.app->find(channelId(Kind::Radio, "", "http://p.invalid/fm"));
	CHECK(c && c->name == "<b>Hi</b>" && c->group == "Mine" && c->number == 1 && f.app->isAdded(*c));
	CHECK(f.st() == PlayState::Playing && f.cursorId() == "tv:t2" && f.app->tab() == Tab::TV);
	r = get("/abcd2345");
	CHECK(has(r, "Added · &lt;b&gt;Hi") && !has(r, "<b>") && has(r, "/abcd2345/delete"));
	// 지우기를 누르면 같은 자리에 취소가 나와야 한다(누른 티가 나고, 두 번 눌러도 지워지지 않게)
	CHECK(has(r, "<details class=\"ask\"><summary><span class=\"yes\">Delete<") && has(r, "<span class=\"no\">Cancel<") && has(r, "</summary><form method=\"post\""));
	CHECK(!has(get("/abcd2345"), "class=\"note"));		// 결과는 한 번만
	EQ(read(f.storage.path("tv.m3u")), mine);
	CHECK(read(f.storage.path("phone-radio.m3u")).find("#EXTM3U\n#EXTINF:-1 group-title=\"Mine\",<b>Hi</b>\nhttp://p.invalid/fm\n") == 0);

	// 잘못된 주소는 적은 것을 돌려준다
	for (const char* u : {"", "ftp://a/b", "file:///etc/passwd", "http://", "javascript:alert(1)"})
	{
		r = go(post("/abcd2345/add", {{"kind", "radio"}, {"url", u}, {"name", "Keep\"me"}}));
		CHECK(r.status == 200 && has(r, "note bad") && has(r, "Keep&quot;me") && has(r, "value=\"radio\" checked"));
	}
	go(post("/abcd2345/add", {{"kind", "radio"}, {"url", "http://p.invalid/fm"}}));
	EQ(f.app->channels().size(), (size_t)4);

	// 목록 추가: 이미 있는 것과 잘못된 줄은 세기만 한다
	std::string m3u = "#EXTM3U\r\n#EXTINF:-1 tvg-id=\"t1\",Same\r\nhttp://p.invalid/s\r\n#EXTINF:-1 tvg-id=\"n1\" group-title=\"G\",New 1\r\nhttp://p.invalid/n1\r\n#EXTINF:-1,Bad\r\nrtsp://p.invalid/\r\n#EXTGRP:G2\r\n#EXTINF:-1 tvg-id=\"n2\",New 2\r\nhttp://p.invalid/n2\r\nhttp://p.invalid/n3";
	EQ(go(post("/abcd2345/list", {{"kind", "tv"}, {"file", m3u}, {"text", ""}})).status, 303);
	r = get("/abcd2345");
	CHECK(has(r, "Channels added: 3 · New address not used, because tv.m3u on the SD card already has the channel: 1 (t 채널 1) · Errors: 1 (line 7: Must be an http or https address)"));
	EQ(f.app->channels().size(), (size_t)7);
	CHECK(f.app->find("tv:n2") && f.app->find("tv:n2")->group == "G2" && f.app->find("tv:t1")->name != "Same");
	CHECK(has(go(post("/abcd2345/list", {{"kind", "tv"}, {"file", ""}, {"text", " \n"}})), "note bad"));
	// 붙여넣은 글이 틀렸으면 그대로 돌려준다
	r = go(post("/abcd2345/list", {{"kind", "tv"}, {"text", "http;//<x>"}}));
	CHECK(r.status == 200 && has(r, "note bad") && has(r, "http;//&lt;x&gt;</textarea>") && has(r, "line 1"));
	// 모두 이미 있는 목록은 잘못이 아니다
	go(post("/abcd2345/list", {{"kind", "tv"}, {"text", "http://p.invalid/n3"}}));
	r = get("/abcd2345");
	CHECK(has(r, "class=\"note\">Already in your lists: 1 (TV 06)<"));
	go(post("/abcd2345/list", {{"kind", "tv"}, {"text", "http://p.invalid/n3\nhttp://p.invalid/n3\n"}}));
	CHECK(has(get("/abcd2345"), "Already in your lists: 1 (TV 06) · Repeated in this list: 1<"));

	// 같은 tvg-id로 다시 올리면 주소를 바꾸고 즐겨찾기와 순서는 그대로 둔다
	const_cast<State&>(f.app->state()).favorites = {"tv:n1"};
	int number = f.app->find("tv:n1")->number;
	go(post("/abcd2345/list", {{"kind", "tv"}, {"text", "#EXTINF:-1 tvg-id=\"n1\",\nhttp://p.invalid/n1?token=2\n#EXTINF:-1 tvg-id=\"t1\",Mine\nhttp://p.invalid/other"}}));
	CHECK(has(get("/abcd2345"), "class=\"note\">Channels updated: 1 · New address not used, because tv.m3u on the SD card already has the channel: 1 (t 채널 1)<"));
	c = f.app->find("tv:n1");
	CHECK(c->url == "http://p.invalid/n1?token=2" && c->name == "New 1" && c->group == "G" && c->number == number && f.app->favorite("tv:n1"));
	EQ(f.app->channels().size(), (size_t)7);
	EQ(read(f.storage.path("tv.m3u")), mine);
	const_cast<State&>(f.app->state()).favorites.clear();
	// 주소가 같으면 tvg-id가 달라도 같은 채널이다. 새 이름을 적으면 이름만 바뀐다
	go(post("/abcd2345/add", {{"kind", "tv"}, {"url", "http://p.invalid/n2"}, {"name", "Renamed"}}));
	CHECK(has(get("/abcd2345"), "Updated · Renamed"));
	CHECK(f.app->find("tv:n2")->name == "Renamed" && f.app->find("tv:n2")->group == "G2" && f.app->channels().size() == 7);
	go(post("/abcd2345/add", {{"kind", "tv"}, {"url", f.app->find("tv:t1")->url}, {"name", "No"}}));
	CHECK(f.app->channels().size() == 7 && f.app->find("tv:t1")->name != "No");
	CHECK(has(go(post("/abcd2345/add", {{"kind", "tv"}, {"url", f.app->find("tv:t1")->url}})), "already in your lists · t 채널 1"));

	// UTF-8이 아닌 목록: 넣고 이유를 말한다. UTF-8로 다시 올리면 이름이 생긴다
	go(post("/abcd2345/list", {{"kind", "tv"}, {"file", "#EXTINF:-1,\xC7\xD1\xB1\xB9\nhttp://p.invalid/k"}}));
	CHECK(has(get("/abcd2345"), "class=\"note\">Channels added: 1 · Not UTF-8: some text is missing<"));
	go(post("/abcd2345/list", {{"kind", "tv"}, {"file", "#EXTINF:-1,한국\nhttp://p.invalid/k"}}));
	std::string k = channelId(Kind::TV, "", "http://p.invalid/k");
	CHECK(f.app->find(k) && f.app->find(k)->name == "한국");
	go(post("/abcd2345/delete", {{"id", k}}));
	EQ(f.app->channels().size(), (size_t)7);

	// 너무 많으면 이유를 말하고 아무것도 바꾸지 않는다. 지우기는 된다
	std::string many = "#EXTM3U\n";
	for (int i = 0; many.size() < (3u << 20); i++) many += "#EXTINF:-1," + std::string(200, 'x') + "\nhttp://p.invalid/m" + std::to_string(i) + "\n";
	std::string before = read(f.storage.path("phone-tv.m3u"));
	go(post("/abcd2345/list", {{"kind", "tv"}, {"file", many}}));
	size_t full = f.app->channels().size();
	CHECK(full > 10000);
	std::string more = many;
	for (size_t at = 0; (at = more.find("invalid/m", at)) != std::string::npos; at += 9) more[at + 8] = 'M';
	CHECK(has(go(post("/abcd2345/list", {{"kind", "tv"}, {"file", more}})), "Too many channels") && f.app->channels().size() == full);
	go(post("/abcd2345/delete", {{"id", channelId(Kind::TV, "", "http://p.invalid/m0")}}));
	EQ(f.app->channels().size(), full - 1);
	write(f.storage.path("phone-tv.m3u"), before);
	f.app->reload(f.now);
	EQ(f.app->channels().size(), (size_t)7);

	// 화면을 닫으면 마지막에 넣은 채널에 커서가 간다. 다시 켜도 남는다
	go(post("/abcd2345/add", {{"kind", "radio"}, {"url", "http://p.invalid/fm"}, {"group", "Mine 2"}}));
	f.press({Btn::B});
	CHECK(f.app->modal() == Modal::None && f.app->tab() == Tab::Radio && f.st() == PlayState::Playing);
	f.app->shutdown();
	f.launch();
	EQ(f.app->channels().size(), (size_t)7);
	EQ(f.cursorId(), channelId(Kind::Radio, "", "http://p.invalid/fm"));

	// 기기에서 지우기: 상세 정보 → X → 확인. 기본은 취소
	f.press({Btn::X, Btn::Start, Btn::Down, Btn::A, Btn::X});
	CHECK(f.app->modal() == Modal::Delete);
	f.press({Btn::A});
	EQ(f.app->channels().size(), (size_t)7);
	f.press({Btn::Start, Btn::Down, Btn::A, Btn::X, Btn::Right, Btn::A});
	CHECK(f.app->modal() == Modal::None);
	EQ(f.app->channels().size(), (size_t)6);
	CHECK(f.app->state().favorites.empty());
	EQ(read(f.storage.path("phone-radio.m3u")), std::string("#EXTM3U\n"));
	// 사용자가 만든 파일의 채널에는 지우기가 없다
	f.press({Btn::L, Btn::Start, Btn::Down, Btn::A, Btn::X});
	CHECK(f.app->modal() == Modal::Detail && !f.app->isAdded(*f.app->detail()));
	f.tapRect(lay::deleteRow);
	CHECK(f.app->modal() == Modal::Detail);
	f.press({Btn::B});
	CHECK(!f.app->deleteAdded("tv:t1", f.now) && !f.app->deleteAdded("tv:none", f.now));

	// 터치로 지우기
	for (int i = 0; i < 9 && f.cursorId() != "tv:n1"; i++) f.press({Btn::Down});
	f.press({Btn::Start, Btn::Down, Btn::A});
	f.tapRect(lay::deleteRow);
	CHECK(f.app->modal() == Modal::Delete);
	f.tapRect(lay::confirm(1));
	CHECK(!f.app->find("tv:n1") && f.app->find("tv:n2") && f.app->find("tv:n2")->group == "G2");

	// 누른 손가락이 버튼 안에서 조금 미끄러져도 눌린다. 버튼을 벗어나면 취소
	for (int i = 0; i < 9 && f.cursorId() != "tv:n2"; i++) f.press({Btn::Down});
	EQ(f.cursorId(), std::string("tv:n2"));
	f.press({Btn::Start, Btn::Down, Btn::A});
	f.slipAt(lay::deleteRow, -40);
	CHECK(f.app->modal() == Modal::Detail);
	f.slipAt(lay::deleteRow, 15);
	CHECK(f.app->modal() == Modal::Delete);
	f.slipAt(lay::confirm(0), -20);
	CHECK(f.app->modal() == Modal::None && f.app->find("tv:n2"));
	f.press({Btn::Start});
	f.slipAt(lay::modalRow(1), 16);
	CHECK(f.app->modal() == Modal::Detail);
	f.press({Btn::B});

	// 휴대폰에서 지우기. 두 번 눌러도 다른 채널은 그대로이고, 지웠다는 말이 남는다
	go(post("/abcd2345/delete", {{"id", "tv:n2"}}));
	go(post("/abcd2345/delete", {{"id", "tv:n2"}}));
	r = get("/abcd2345");
	CHECK(has(r, "class=\"note\">Deleted · Renamed<"));
	go(post("/abcd2345/delete", {{"id", "tv:n2"}}));		// 첫 답은 브라우저가 버렸을 수 있다
	CHECK(has(get("/abcd2345"), "class=\"note\">Deleted · Renamed<"));
	go(post("/abcd2345/delete", {{"id", "tv:none"}}));
	CHECK(!has(get("/abcd2345"), "class=\"note"));
	go(post("/abcd2345/delete", {{"id", "tv:t1"}}));
	EQ(f.app->channels().size(), (size_t)4);
	// 이름이 없는 채널은 지우면 번호가 당겨져 같은 이름이 남는다. 서버 이름으로 가린다. 주소의 나머지는 보이지 않는다
	r = get("/abcd2345");
	CHECK(has(r, "TV 04 (p.invalid)<small>") && !has(r, "p.invalid/n3"));
	go(post("/abcd2345/delete", {{"id", channelId(Kind::TV, "", "http://p.invalid/n3")}}));
	CHECK(has(get("/abcd2345"), "class=\"note\">Deleted · TV 04 (p.invalid)<") && f.app->channels().size() == 3);
	go(post("/abcd2345/add", {{"kind", "tv"}, {"url", "http://p.invalid/n3"}}));
	go(post("/abcd2345/clear", {}));
	EQ(f.app->channels().size(), (size_t)3);
	EQ(read(f.storage.path("tv.m3u")), mine);

	// 사용자가 같은 채널을 tv.m3u에도 적으면 그쪽을 쓰고 한 번만 보인다
	go(post("/abcd2345/list", {{"kind", "tv"}, {"text", "#EXTINF:-1 tvg-id=\"own\",Phone\nhttp://p.invalid/o"}}));
	write(f.storage.path("tv.m3u"), mine + "#EXTINF:-1 tvg-id=\"own\",Card\nhttp://p.invalid/o\n");
	f.app->reload(f.now);
	EQ(f.app->channels().size(), (size_t)4);
	CHECK(f.app->find("tv:own")->name == "Card" && !f.app->isAdded(*f.app->find("tv:own")));

	// 쓸 수 없는 카드
	chmod(f.storage.dir.c_str(), 0500);
	if (access(f.storage.dir.c_str(), W_OK) != 0)
	{
		go(post("/abcd2345/add", {{"kind", "tv"}, {"url", "http://p.invalid/z"}}));
		EQ(f.app->channels().size(), (size_t)4);
	}
	chmod(f.storage.dir.c_str(), 0755);

	// 빈 카드에서 시작: A로 열고 넣은 뒤 B로 닫으면 그 채널이 보인다. 절전에 들어가면 닫힌다
	Fixture g(0, 0);
	g.press({Btn::A, Btn::A});
	CHECK(g.app->modal() == Modal::Phone);
	page.answer(*g.app, code, post("/abcd2345/add", {{"kind", "radio"}, {"url", "http://p.invalid/fm"}, {"name", "FM"}}), g.now);
	CHECK(!g.app->emptyLibrary() && g.app->modal() == Modal::Phone);
	g.app->setPhone("http://1.2.3.4:8090/abcd2345");
	g.press({Btn::A, Btn::X, Btn::Down});
	CHECK(g.app->modal() == Modal::Phone && g.player.opened.empty());
	g.app->suspend(g.now);
	CHECK(g.app->modal() == Modal::None && g.app->phone().empty());
	CHECK(g.app->tab() == Tab::Radio && g.app->rows().size() == 1);
	// 하나뿐인 채널을 듣다가 지우면 멈춘다(빈 화면에는 정지 버튼이 없다)
	g.press({Btn::A});
	g.playing();
	CHECK(g.st() == PlayState::Playing);
	CHECK(g.app->deleteAdded(g.app->channels()[0].id, g.now) && g.app->emptyLibrary() && g.st() == PlayState::Stopped);

	// 그대로 쓸 수 없는 주소는 저장하지 않고, 고친 주소를 보여 준 뒤 다시 보내게 한다
	Fixture w(1, 0);
	w.press({Btn::Start, Btn::Down, Btn::Down, Btn::A, Btn::A});
	HttpRequest open;
	open.method = "GET";
	open.path = "/abcd2345";
	std::string form = page.answer(*w.app, code, open, w.now).body;
	CHECK(form.find("type=\"url\"") == std::string::npos && form.find("placeholder=\"https://\"") == std::string::npos);
	EQ(std::string(page.last()), std::string("page"));
	auto box = [&](const std::string& body) { size_t p = body.find("name=\"url\" value=\"") + 18; return body.substr(p, body.find('"', p) - p); };
	for (auto& t : std::vector<std::pair<const char*, const char*>>{
		{"p.invalid/fm.m3u8?a=1", "https://p.invalid/fm.m3u8?a=1"}, {"p.invalid", "https://p.invalid"}, {"p.invalid:443/x", "https://p.invalid:443/x"},
		{"p.invalid:8000/fm", "http://p.invalid:8000/fm"}, {"203.0.113.5/fm", "http://203.0.113.5/fm"}, {"203.0.113.5:8000", "http://203.0.113.5:8000"},
		{"우리 라디오 https://p.invalid/x", "https://p.invalid/x"}, {"http://p.invalid/x 음악", "http://p.invalid/x"}, {"p.invalid/r?u=http://q.invalid/c", "https://p.invalid/r?u=http://q.invalid/c"}})
	{
		HttpReply a = page.answer(*w.app, code, post("/abcd2345/add", {{"kind", "radio"}, {"url", t.first}, {"name", "FM"}}), w.now);
		EQ(a.status, 200);
		EQ(box(a.body), std::string(t.second));
		CHECK(a.body.find("value=\"FM\"") != std::string::npos && a.body.find("note bad") != std::string::npos);
		EQ(std::string(page.last()), std::string("add: asked to confirm"));
	}
	// 무엇을 넣으려 했는지 알 수 없으면 적은 그대로 돌려준다
	for (const char* u : {"hello", "/a.b", "https:/p.invalid/x", "https:p.invalid/x", "https.//p.invalid/x", "http:p.invalid:8000/fm", "rtmp://p.invalid/x", "a b.invalid/x", "p.invalid:99999/x", "p.invalid:80a/x",
		"http://p.invalid:80800/x", "https://p.invalid:8000fm", "http://p.invalid/1 http://p.invalid/2", "user@p.invalid/x", "...", "p.invalid./x"})
	{
		HttpReply a = page.answer(*w.app, code, post("/abcd2345/add", {{"kind", "tv"}, {"url", u}}), w.now);
		EQ(a.status, 200);
		EQ(box(a.body), std::string(u));
	}
	EQ(w.app->channels().size(), (size_t)1);
	// 고친 주소를 다시 보내면 들어간다. 보이지 않는 빈칸은 묻지 않고 뺀다
	EQ(page.answer(*w.app, code, post("/abcd2345/add", {{"kind", "radio"}, {"url", "http://p.invalid:8000/fm"}}), w.now).status, 303);
	EQ(std::string(page.last()), std::string("add: saved"));
	EQ(page.answer(*w.app, code, post("/abcd2345/add", {{"kind", "radio"}, {"url", "\xE2\x80\x8B" "https://[2001:db8::1]:8000/x\xC2\xA0"}}), w.now).status, 303);
	EQ(w.app->channels().size(), (size_t)3);
	CHECK(w.app->find(channelId(Kind::Radio, "", "https://[2001:db8::1]:8000/x")) != nullptr);
	// 목록 칸에 주소 하나만 붙여넣어도 같다
	HttpReply one = page.answer(*w.app, code, post("/abcd2345/list", {{"kind", "tv"}, {"file", ""}, {"text", "p.invalid/live.m3u8\r\n"}}), w.now);
	CHECK(one.status == 200 && one.body.find(">https://p.invalid/live.m3u8</textarea>") != std::string::npos);
	EQ(page.answer(*w.app, code, post("/abcd2345/list", {{"kind", "tv"}, {"file", ""}, {"text", "p.invalid/1\np.invalid/2"}}), w.now).status, 200);
	EQ(std::string(page.last()), std::string("list: no channels"));
	page.answer(*w.app, "zzzz9999", post("/abcd2345/add", {{"kind", "tv"}, {"url", "http://p.invalid/late"}}), w.now);
	EQ(std::string(page.last()), std::string("sent to an old page"));
	EQ(w.app->channels().size(), (size_t)3);

	// 잘못 넣은 것을 지우고 다시 넣어도 닫을 때 그 채널로 간다
	Fixture n(3, 0);
	n.press({Btn::Start, Btn::Down, Btn::Down, Btn::A, Btn::A});
	page.answer(*n.app, code, post("/abcd2345/add", {{"kind", "radio"}, {"url", "http://p.invalid/typo"}}), n.now);
	page.answer(*n.app, code, post("/abcd2345/clear", {}), n.now);
	page.answer(*n.app, code, post("/abcd2345/add", {{"kind", "radio"}, {"url", "http://p.invalid/right"}}), n.now);
	n.press({Btn::B});
	EQ(n.cursorId(), channelId(Kind::Radio, "", "http://p.invalid/right"));
	// 재생 화면에서 열어 여러 개를 넣으면 목록의 마지막에 넣은 것으로. 방송은 그대로 나온다
	n.press({Btn::L, Btn::A});
	n.playing();
	n.press({Btn::Start, Btn::Down, Btn::Down, Btn::A, Btn::A});
	for (const char* u : {"http://p.invalid/x", "http://p.invalid/y", "http://p.invalid/z"})
		page.answer(*n.app, code, post("/abcd2345/add", {{"kind", "radio"}, {"url", u}}), n.now);
	n.app->deleteAdded(channelId(Kind::Radio, "", "http://p.invalid/z"), n.now);
	n.press({Btn::B});
	CHECK(n.app->screen() == Screen::List && n.st() == PlayState::Playing);
	EQ(n.cursorId(), channelId(Kind::Radio, "", "http://p.invalid/y"));
	// 아무것도 넣지 않았으면 보던 화면으로
	n.press({Btn::Select, Btn::Start, Btn::Down, Btn::Down, Btn::A, Btn::A, Btn::B});
	CHECK(n.app->screen() == Screen::Player);
	// 남은 빈 휴대폰 파일이 있어도, 채널 파일이 잠깐 없을 때 기존 목록을 지킨다
	n.app->clearAdded(n.now);
	std::string own = read(n.storage.path("tv.m3u"));
	unlink(n.storage.path("tv.m3u").c_str());
	n.app->reload(n.now);
	EQ(n.app->channels().size(), (size_t)3);
	// 쓸 수 없는 줄만 남은 휴대폰 파일은 다시 읽기를 막지 않는다
	write(n.storage.path("tv.m3u"), own + "http://p.invalid/4\n");
	write(n.storage.path("phone-tv.m3u"), "rtsp://bad/1\n");
	n.app->reload(n.now);
	EQ(n.app->channels().size(), (size_t)4);

	// 사용자의 파일에 있는 채널을 다른 주소로 올리면 바꾸지 않았다고 알린다
	Fixture kf(1, 0);
	const Channel mine1 = kf.app->channels()[0];
	std::string ownId = mine1.id.substr(3), ownFile = read(kf.storage.path("tv.m3u"));
	auto put3 = [&](const std::string& t) { return page.answer(*kf.app, code, post("/abcd2345/list", {{"kind", "tv"}, {"text", t}}), kf.now); };
	HttpReply kr = put3("#EXTINF:-1 tvg-id=\"" + ownId + "\",Z\nhttp://moved.invalid/1\n");
	CHECK(kr.status == 200 && has(kr, "New address not used, because tv.m3u on the SD card already has the channel: 1 (" + mine1.label() + ")"));
	CHECK(kf.app->channels().size() == 1 && kf.app->channels()[0].url == mine1.url && read(kf.storage.path("tv.m3u")) == ownFile);
	// 올린 목록에 따로 적힌 채널은 주소가 같아도 둘 다 둔다
	put3("#EXTINF:-1 tvg-id=\"hd\",HD\n" + mine1.url + "\n#EXTINF:-1 tvg-id=\"" + ownId + "\",Z\n" + mine1.url + "\n");
	CHECK(kf.app->channels().size() == 2 && kf.app->find("tv:hd") && kf.app->find(mine1.id)->label() == mine1.label());

	// 번호식 주소가 한 칸씩 밀린 목록: 채널이 서로 바뀌지 않고 모두 남는다
	Fixture v(0, 0);
	auto put2 = [&](const std::string& t) { page.answer(*v.app, code, post("/abcd2345/list", {{"kind", "tv"}, {"text", t}}), v.now); };
	auto ext = [](const std::string& id, int url) { return "#EXTINF:-1 tvg-id=\"" + id + "\"," + id + "\nhttp://s.invalid/" + std::to_string(url) + "\n"; };
	put2(ext("news", 1) + ext("sports", 2));
	put2(ext("movies", 1) + ext("news", 2) + ext("sports", 3));
	EQ(v.app->channels().size(), (size_t)3);
	for (auto& x : {std::make_pair("news", 2), std::make_pair("sports", 3), std::make_pair("movies", 1)})
	{
		const Channel* c = v.app->find(std::string("tv:") + x.first);
		CHECK(c && c->name == x.first && c->url == "http://s.invalid/" + std::to_string(x.second));
	}
	put2(ext("movies", 1) + ext("news", 2) + ext("sports", 3));
	EQ(v.app->channels().size(), (size_t)3);

	// 재생 중에 주소가 바뀌면 끊지 않고 다음 연결부터 새 주소로. 아직 안 나오면 A로 바로 새 주소에 연결한다
	v.press({Btn::A});
	std::string id = v.player.opened.back().second;
	EQ(id, std::string("tv:news"));
	put2(ext("news", 7));
	size_t opens = v.player.opened.size();
	v.press({Btn::Select, Btn::A});
	CHECK(v.player.opened.size() == opens + 1 && v.player.url == "http://s.invalid/7");
	v.playing();
	put2(ext("news", 8));
	v.press({Btn::Select, Btn::A});
	CHECK(v.player.opened.size() == opens + 1 && v.st() == PlayState::Playing);
	v.player.push(PlayerEvent::Error, v.player.last(), Err::Network);
	v.run(3000);
	CHECK(v.player.opened.size() == opens + 2 && v.player.url == "http://s.invalid/8");

	// 다시 켠 뒤 채널을 더 넣고 다시 보면 이전·다음으로 새 채널에도 간다. 그룹에서 고른 순서는 그대로다
	Fixture o(1, 0);
	o.press({Btn::A});
	o.playing();
	o.app->shutdown();
	o.launch();
	page.answer(*o.app, code, post("/abcd2345/list", {{"kind", "tv"}, {"text", "http://p.invalid/1\nhttp://p.invalid/2"}}), o.now);
	o.press({Btn::Select, Btn::A});
	EQ(o.app->orderCount(), 3);
	CHECK(o.app->canStep());
	Fixture q(4, 0);
	q.press({Btn::Y, Btn::Down, Btn::A, Btn::A});
	q.playing();
	q.press({Btn::A, Btn::A});
	EQ(q.app->orderCount(), 2);

	Fixture h(0, 0);
	h.tapRect(lay::empty(0));
	CHECK(h.app->modal() == Modal::Add);
	h.tapRect(lay::modalRow(0));
	CHECK(h.app->modal() == Modal::Phone);
	h.tapRect(lay::modalClose());
	CHECK(h.app->modal() == Modal::None);
}

// ---- 주소로 받은 목록

static std::string entry(const std::string& id, const std::string& group, const std::string& name, const std::string& url, const std::string& more = "")
{
	return "#EXTINF:-1 tvg-id=\"" + id + "\" tvg-logo=\"https://logo.invalid/a.png\" group-title=\"" + group + "\"" + more + "," + name + "\n" + url + "\n";
}

// iptv-org의 목록과 같은 모양
static std::string worldList()
{
	return "#EXTM3U x-tvg-url=\"https://epg.invalid/guide.xml\"\n"
		+ entry("Alpha.kr@SD", "News", "알파 뉴스 (720p) [Not 24/7]", "https://a.invalid/1.m3u8")
		+ entry("Beta.kr@HD", "Music;Culture", "Beta (1080p)", "https://a.invalid/2.m3u8")
		+ entry("Gamma.jp@SD", "Animation;Kids", "ガンマ", "https://a.invalid/3.m3u8")
		+ entry("Delta.fr@SD", "Undefined", "Delta", "https://a.invalid/4.m3u8")
		+ entry("Echo.us@SD", "News", "Echo", "https://a.invalid/5.m3u8")
		+ entry("Radio.us@SD", "News", "Old", "rtmp://a.invalid/6");
}

static void testListText()
{
	ParseResult p = parseM3u(worldList(), Kind::TV, "");
	EQ(p.channels.size(), (size_t)5);
	EQ(p.errors, 1);
	EQ(p.channels[1].groupLabel(), std::string("Music, Culture"));
	CHECK(p.channels[1].inGroup("Music") && p.channels[1].inGroup("Culture") && !p.channels[1].inGroup("Cult") && !p.channels[1].inGroup("Music;Culture"));
	CHECK(p.channels[3].group.empty() && p.channels[3].inGroup(tr(S::GroupOther)));
	EQ(countryOf(p.channels[2].id), std::string("jp"));
	EQ(p.channels[2].land, std::string("jp"));
	EQ(p.channels[3].groupLabel(), std::string("France"));		// 그룹이 없으면 나라
	for (const char* id : {"tv:a.kr", "tv:kr@SD", "tv:a.KR@SD", "tv:a.kor@SD", "", "@", "tv:#0123456789abcdef"}) EQ(countryOf(id), std::string());
	Channel own;
	own.group = "Undefined";
	p = parseM3u("#EXTINF:-1 tvg-id=\"x\" group-title=\"Undefined\",X\nhttp://a.invalid/x", Kind::TV, "");
	EQ(p.channels[0].group, std::string("Undefined"));		// 사용자가 적은 그룹 이름은 그대로 둔다
	for (const char* g : {";", " ; ; ", ";a", "a;;b "})
	{
		own.group = g;
		CHECK(!own.groupLabel().empty() && own.groupLabel()[0] != ',');
	}

	// 방송을 여는 데 필요한 값. 속성과 다음 줄 가운데 다음 줄이 앞선다
	p = parseM3u("#EXTINF:-1 tvg-id=\"a\" http-referrer=\"https://r.invalid/\" http-user-agent=\"UA, 1.0 (x)\",A\n#EXTVLCOPT:http-referrer=https://r2.invalid/\nhttp://a.invalid/a\n"
		"#EXTINF:-1 tvg-id=\"b\",B\nhttp://a.invalid/b\n#EXTVLCOPT:http-user-agent=Only\n#EXTINF:-1 tvg-id=\"c\",C\nhttp://a.invalid/c\n"
		"#EXTINF:-1 tvg-id=\"d\" http-referrer=\"한글\" http-user-agent=\"" + std::string(501, 'x') + "\",D\nhttp://a.invalid/d\n#EXTVLCOPT:network-caching=100\n#EXTVLCOPT:broken\n", Kind::TV, "");
	EQ(p.channels.size(), (size_t)4);
	CHECK(p.channels[0].referrer == "https://r2.invalid/" && p.channels[0].agent == "UA, 1.0 (x)" && p.channels[0].name == "A");
	CHECK(p.channels[1].referrer.empty() && p.channels[1].agent.empty() && p.channels[2].agent == "Only");
	CHECK(p.channels[3].referrer.empty() && p.channels[3].agent.empty());
	for (Channel c : p.channels)
	{
		ParseResult again = parseM3u(m3uEntry(c), Kind::TV, "");
		CHECK(again.channels.size() == 1 && again.channels[0].id == c.id && again.channels[0].referrer == c.referrer && again.channels[0].agent == c.agent && again.channels[0].url == c.url);
	}
	EQ(editEntries("#EXTINF:-1 tvg-id=\"a\",A\n#EXTVLCOPT:http-user-agent=X\nhttp://a.invalid/a\n#EXTVLCOPT:http-user-agent=Y\n#EXTINF:-1 tvg-id=\"b\",B\nhttp://a.invalid/b\n", Kind::TV, {{"tv:b", ""}}),
		std::string("#EXTINF:-1 tvg-id=\"a\",A\n#EXTVLCOPT:http-user-agent=X\nhttp://a.invalid/a\n"));

	// 채널 목록인지, 방송 하나의 재생목록인지
	CHECK(isChannelList(worldList(), Kind::TV) && isChannelList(worldList(), Kind::Radio) && isChannelList(worldList().substr(0, 700), Kind::TV, 2));
	CHECK(!isChannelList("#EXTM3U\n#EXT-X-TARGETDURATION:5\n#EXTINF:5,\na.ts\n#EXTINF:5,\nb.ts\n", Kind::TV));
	CHECK(!isChannelList("#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=1\na.m3u8\n", Kind::TV) && !isChannelList("", Kind::TV) && !isChannelList("http://a.invalid/live", Kind::TV));
	const std::string mirrors = "#EXTM3U\n#EXTINF:-1,(#1) FM\nhttp://a.invalid/1\n#EXTINF:-1,(#2) FM\nhttp://a.invalid/2\n", one = "#EXTINF:-1 group-title=\"G\",A\nhttp://a.invalid/1\n";
	CHECK(!isChannelList(mirrors, Kind::Radio) && isChannelList(mirrors, Kind::TV));
	CHECK(isChannelList(one, Kind::TV) && !isChannelList(one, Kind::TV, 2));

	// 주소
	const std::string all = "https://iptv-org.github.io/iptv/index.m3u";
	for (const char* u : {"https://iptv-org.github.io/iptv/index.m3u", "https://github.com/iptv-org/iptv", "https://github.com/iptv-org/iptv/", "https://www.github.com/iptv-org/iptv?tab=readme-ov-file#playlists", "https://iptv-org.github.io/iptv/", "https://iptv-org.github.io/", "https://iptv-org.github.io"})
		EQ(listAddress(u), all);
	EQ(listAddress("https://github.com/iptv-org/iptv/blob/master/streams/kr.m3u"), std::string("https://raw.githubusercontent.com/iptv-org/iptv/master/streams/kr.m3u"));
	for (const char* u : {"https://github.com/iptv-org/epg", "http://a.invalid/b?u=https://github.com/iptv-org/iptv", "https://github.com.evil.invalid/iptv-org/iptv", "http://a.invalid", ""}) EQ(listAddress(u), std::string(u));
	CHECK(mayBeList(all) && mayBeList("http://u:p@a.invalid:8080/get.php?username=u&password=p&type=m3u_plus&output=ts") && mayBeList("http://a.invalid/X.M3U?a=1"));
	CHECK(!mayBeList("http://a.invalid/live.m3u8") && !mayBeList("http://a.invalid/") && !mayBeList("http://a.invalid/a.mp3?x=.m3u"));
	EQ(iptvOrgList("kr"), std::string("https://iptv-org.github.io/iptv/countries/kr.m3u"));
	auto label = [](const std::string& url, const std::string& name = "") { LinkedList l; l.url = url; l.name = name; return l.label(); };
	setLang(Lang::Ko);
	EQ(label(iptvOrgList("kr")), std::string("iptv-org · 대한민국"));
	EQ(label(all), std::string("iptv-org · 모든 나라"));
	EQ(label("https://iptv-org.github.io/iptv/languages/kor.m3u"), std::string("iptv-org · kor"));
	setLang(Lang::En);
	EQ(label("http://user:secret@a.invalid:8080/dir/my.m3u?token=secret"), std::string("a.invalid · my.m3u"));
	EQ(label("http://a.invalid/get.php?username=u&password=secret&type=m3u"), std::string("a.invalid"));
	EQ(label("http://a.invalid/x.m3u", "거실"), std::string("거실"));

	std::vector<LinkedList> v(2), back;
	v[0].id = 3; v[0].url = "http://a.invalid/\"q\".m3u"; v[0].name = "이름\t\"";
	v[1].id = 7; v[1].url = all; v[1].kind = Kind::Radio;
	CHECK(readLists(listsJson(v), back) && back.size() == 2 && back[0].url == v[0].url && back[0].name == v[0].name && back[1].id == 7 && back[1].kind == Kind::Radio);
	CHECK(!readLists("[]", back) && !readLists("{", back) && back.empty());
	CHECK(readLists("{\"lists\":[{\"id\":1,\"url\":\"rtsp://a\"},{\"id\":0,\"url\":\"http://a.invalid/\"},{\"id\":2,\"url\":\"http://a.invalid/\"},{\"id\":2,\"url\":\"http://b.invalid/\"},{\"url\":5},7]}", back) && back.size() == 1 && back[0].id == 2);

	// 나라 이름과 순서
	for (Lang l : {Lang::En, Lang::Zh, Lang::Ko})
	{
		setLang(l);
		for (Kind k : {Kind::TV, Kind::Radio})
		{
			auto c = listedCountries(k);
			CHECK(c.size() > 150 && std::is_sorted(c.begin(), c.end(), countryBefore));
			if (l != Lang::En) EQ(c[0], std::string(l == Lang::Ko ? "kr" : "cn"));
			std::unordered_set<std::string> seen;
			for (auto& x : c) CHECK(x.size() == 2 && !countryName(x).empty() && seen.insert(countryName(x)).second);
			int turns = 0;
			std::unordered_set<int> used;
			for (size_t i = 0; i < c.size(); i++) if (!i || countryInitial(c[i]) != countryInitial(c[i - 1])) { turns++; CHECK(used.insert((int)countryInitial(c[i])).second); }
			CHECK(turns > 10 && turns < 30);
		}
		EQ(countryName("zq"), std::string("ZQ"));
	}
	// 그 종류의 목록이 있는 나라만 나온다. 그린란드는 라디오만, 서사하라는 TV만 있다
	for (Kind k : {Kind::TV, Kind::Radio})
	{
		auto c = listedCountries(k);
		CHECK((std::count(c.begin(), c.end(), "gl") == 1) == (k == Kind::Radio) && (std::count(c.begin(), c.end(), "eh") == 1) == (k == Kind::TV));
	}
	EQ(countryName("uk"), std::string("영국"));
	setLang(Lang::En);
}

static void testLists()
{
	Fixture f(3, 2);
	const std::string url = "https://iptv-org.github.io/iptv/index.m3u", mine = read(f.storage.path("tv.m3u"));
	App& a = *f.app;
	std::vector<std::string> logs;
	a.onList = [&](int id, Err e, int n) { logs.push_back(std::to_string(id) + " " + errKey(e) + " " + std::to_string(n)); };
	f.press({Btn::A});
	f.playing();
	CHECK(a.importList(Kind::Radio, url, "", f.now) && a.importing() && f.net.url == url);
	f.net.got = 1300 << 10;
	f.run(100);
	CHECK(a.toast().find("1.2 MB") != std::string::npos && a.importing() && a.channels().size() == 5);
	CHECK(!a.importList(Kind::TV, "http://b.invalid/x.m3u", "", f.now) && f.net.started == 1);		// 한 번에 하나
	EQ(a.toast(), std::string(tr(S::ListBusy)));
	f.net.answer(worldList());
	f.run(100);
	CHECK(!a.importing() && a.imported().ok && a.channels().size() == 10 && f.st() == PlayState::Playing);
	EQ(a.toast(), tr(S::ListDone, "5", "iptv-org · " + std::string(tr(S::AllCountries))));
	CHECK(a.imported().text.find(tr(S::WebSkipped, 1)) != std::string::npos && a.issues().empty());
	CHECK(a.lists().size() == 1 && a.lists()[0].kind == Kind::TV && a.listSize(a.lists()[0].id) == 5);
	EQ(read(f.storage.path("list-1.m3u")), worldList());
	CHECK(read(f.storage.path("tv.m3u")) == mine && access(f.storage.path("list-new.m3u").c_str(), F_OK) != 0);
	EQ(logs.back(), std::string("1 none 5"));
	CHECK(f.cursorId() == "tv:t1" && a.rows().size() == 8);		// 받는 동안 보던 자리는 그대로다
	EQ(a.sourceName(*a.find("tv:Echo.us@SD")), a.lists()[0].label());
	EQ(a.sourceName(*a.find("tv:t1")), std::string("tv.m3u"));

	// 그룹: 사용자의 것이 먼저, 받은 것은 이름순, 그 뒤에 나라
	auto names = [&] { std::string s; for (auto& g : f.app->groups()) s += g.name + ":" + std::to_string(g.count) + " "; return s; };
	f.press({Btn::B});
	EQ(names(), std::string("All groups:8 그룹1:2 그룹0:1 Animation:1 Culture:1 Kids:1 Music:1 News:2 Other:1 France:1 Japan:1 South Korea:2 United States:1 "));
	f.press({Btn::Y});
	CHECK(a.modal() == Modal::Groups && a.modalCursor() == 0);
	auto jump = [&](Btn b, int to) { f.press({b}); EQ(f.app->modalCursor(), to); };
	jump(Btn::R, 9); jump(Btn::R, 10); jump(Btn::R, 11); jump(Btn::R, 12); jump(Btn::R, 12);
	jump(Btn::L, 11); jump(Btn::L, 10); jump(Btn::L, 9); jump(Btn::L, 0); jump(Btn::L, 0);
	jump(Btn::R, 9); jump(Btn::R, 10); jump(Btn::R, 11);
	f.press({Btn::A});
	CHECK(a.modal() == Modal::None && a.rows().size() == 2 && a.groupName() == "South Korea");
	f.press({Btn::Y});
	EQ(a.modalCursor(), 11);
	f.press({Btn::Up, Btn::Up, Btn::Up, Btn::Up, Btn::A});
	EQ(a.groupName(), std::string("News"));
	CHECK(a.rows().size() == 2 && f.cursorId() == "tv:Alpha.kr@SD");
	f.press({Btn::Y, Btn::R, Btn::R, Btn::R, Btn::A, Btn::Down, Btn::X, Btn::A});
	CHECK(f.player.url == "https://a.invalid/2.m3u8" && a.orderCount() == 2 && a.orderIndex() == 1);
	f.playing();
	f.press({Btn::L});
	CHECK(f.player.url == "https://a.invalid/1.m3u8" && a.orderIndex() == 0);
	f.playing();
	a.shutdown();

	// 다시 켜면 인터넷 없이 그대로 보인다
	f.launch();
	App& b = *f.app;
	CHECK(b.channels().size() == 10 && b.groupName() == "South Korea" && b.favorite("tv:Beta.kr@HD") && f.net.started == 1);
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::A});	// 목록 다시 읽기는 사용자의 파일만 읽는다
	CHECK(b.channels().size() == 10 && b.modal() == Modal::None && f.net.started == 1);
	int id = b.lists()[0].id;

	// 새로 받기: 실패하면 전의 것을 쓰고, 성공하면 바꾼다
	struct { Err err; S text; } bad[] = {{Err::Network, S::ListFailed}, {Err::Timeout, S::ListFailed}, {Err::Denied, S::ListDenied}, {Err::NotFound, S::ListNotFound}, {Err::Tls, S::ErrTls}};
	for (auto& x : bad)
	{
		CHECK(b.importList(Kind::TV, url, "", f.now));
		f.net.fail(x.err);
		f.run(100);
		CHECK(!b.imported().ok && b.toast() == tr(x.text) && b.channels().size() == 10 && read(f.storage.path("list-1.m3u")) == worldList());
	}
	for (const char* text : {"", "<!DOCTYPE html><html><body>404</body></html>", "#EXTM3U\n#EXT-X-TARGETDURATION:5\n#EXTINF:5,\na.ts\n", "#EXTM3U\n"})
	{
		CHECK(b.importList(Kind::TV, url, "", f.now));
		f.net.answer(text);
		f.run(100);
		CHECK(!b.imported().ok && b.toast() == tr(S::ListNone) && b.channels().size() == 10 && read(f.storage.path("list-1.m3u")) == worldList());
	}
	CHECK(b.importList(Kind::TV, url, "", f.now));
	IFetcher::Result big;
	big.tooBig = true;
	f.net.q.push_back({big, ""});
	f.run(100);
	CHECK(b.toast() == tr(S::ListTooBig, 12) && b.lists().size() == 1);
	CHECK(b.importList(Kind::TV, url, "", f.now));
	f.net.answer(entry("Alpha.kr@SD", "News", "새 이름", "https://a.invalid/new.m3u8") + entry("t1", "x", "겹침", "https://a.invalid/dup"));
	f.run(100);
	CHECK(b.lists().size() == 1 && b.lists()[0].id == id && b.channels().size() == 6 && b.find("tv:Alpha.kr@SD")->name == "새 이름");
	EQ(b.find("tv:t1")->url, std::string("https://example.invalid/t1"));		// 사용자의 파일이 앞선다
	EQ(b.playback().channel().url, std::string("https://a.invalid/new.m3u8"));
	EQ(names(), std::string("All groups:4 그룹1:2 그룹0:1 News:1 South Korea:1 "));

	// 받는 중에 그만두기, 덮개 닫기, 앱 끄기
	CHECK(b.importList(Kind::TV, "http://b.invalid/x.m3u", "", f.now));
	b.cancelImport(f.now);
	CHECK(!b.importing() && f.net.stopped == 1 && b.lists().size() == 1);
	CHECK(b.importList(Kind::TV, "http://b.invalid/x.m3u", "", f.now));
	b.suspend(f.now);
	CHECK(!b.importing() && f.net.stopped == 2);
	CHECK(b.importList(Kind::TV, "http://b.invalid/x.m3u", "거실", f.now));
	f.net.answer(entry("Z.kr@SD", "", "Z", "https://z.invalid/z"));
	f.run(100);
	CHECK(b.lists().size() == 2 && b.lists()[1].id == 2 && b.lists()[1].label() == "거실" && access(f.storage.path("list-2.m3u").c_str(), F_OK) == 0);

	// 지우기. 즐겨찾기는 남겨 두어 다시 받으면 돌아온다
	f.press({Btn::A});
	CHECK(b.dropList(1, f.now) && !b.dropList(1, f.now) && b.lists().size() == 1 && !b.find("tv:Alpha.kr@SD"));
	CHECK(access(f.storage.path("list-1.m3u").c_str(), F_OK) != 0 && read(f.storage.path("lists.json")).find("index.m3u") == std::string::npos);
	CHECK(b.importList(Kind::TV, url, "", f.now));
	f.net.answer(worldList());
	f.run(100);
	CHECK(b.lists().size() == 2 && b.lists()[1].id == 3 && b.favorite("tv:Beta.kr@HD") && b.find("tv:Beta.kr@HD"));
	b.shutdown();

	// 망가진 lists.json은 남겨 두고 시작한다. 목록 파일이 없어진 목록은 0개로 보이고 새로 받을 수 있다
	unlink(f.storage.path("list-3.m3u").c_str());
	f.launch();
	CHECK(f.app->lists().size() == 2 && f.app->listSize(3) == 0 && f.app->listSize(2) == 1);
	write(f.storage.path("lists.json"), "{\"lists\": [");
	f.launch();
	CHECK(f.app->lists().empty() && f.app->channels().size() == 5 && read(f.storage.path("lists.broken-1.json")) == "{\"lists\": [");

	// 쓸 수 없는 카드
	chmod(f.storage.dir.c_str(), 0555);
	if (access(f.storage.dir.c_str(), W_OK) != 0)
	{
		CHECK(f.app->importList(Kind::TV, url, "", f.now));
		f.net.answer(worldList());
		f.run(100);
		CHECK(!f.app->imported().ok && f.app->toast() == tr(S::PhoneCantSave) && f.app->lists().empty() && f.app->channels().size() == 5);
		f.launch();
		int before = f.net.started;
		CHECK(!f.app->importList(Kind::TV, url, "", f.now) && f.net.started == before);
	}
	chmod(f.storage.dir.c_str(), 0755);

	// 너무 많은 목록
	f.launch();
	for (size_t i = 0; i <= MaxLists; i++)
	{
		bool ok = f.app->importList(Kind::Radio, "http://b.invalid/" + std::to_string(i) + ".m3u", "", f.now);
		EQ(ok, i < MaxLists);
		if (!ok) break;
		f.net.answer(entry("n" + std::to_string(i), "", "N", "http://n.invalid/" + std::to_string(i)));
		f.run(50);
	}
	CHECK(f.app->lists().size() == MaxLists && f.app->toast() == tr(S::ListsFull));
	CHECK(f.app->importList(Kind::Radio, "http://b.invalid/0.m3u", "", f.now));		// 새로 받는 것은 된다
}

static std::string station(int n, const std::string& name, const std::string& url)
{
	char id[40];
	snprintf(id, sizeof id, "c038a859-7be1-11e9-aa30-%012d", n);
	return std::string("#RADIOBROWSERUUID:") + id + "\r\n#EXTINF:1," + name + "\r\n" + url + "\r\n\r\n";
}

// Radio Browser의 나라별 방송국
static void testRadioBrowser()
{
	const std::string kr = "https://all.api.radio-browser.info/m3u/stations/bycountrycodeexact/KR?hidebroken=true&order=clickcount&reverse=true&limit=100000";
	const std::string text = "#EXTM3U\r\n" + station(1, "KBS, 클래식 \"FM\"", "http://a.invalid/1.pls") + station(2, "", "https://a.invalid/2") + station(1, "같은 번호", "https://a.invalid/3");
	setLang(Lang::Ko);
	ParseResult p = parseM3u(text, Kind::Radio, "");
	CHECK(p.channels.size() == 2 && p.duplicates == 1 && p.errors == 0);
	EQ(p.channels[0].id, std::string("radio:c038a859-7be1-11e9-aa30-000000000001"));
	EQ(p.channels[0].name, std::string("KBS, 클래식 \"FM\""));
	EQ(p.channels[1].label(), std::string("라디오 02"));
	// 번호가 이상하면 쓰지 않고, 다음 방송으로 넘어가지도 않는다. tvg-id가 있으면 그것이 앞선다
	p = parseM3u("#RADIOBROWSERUUID:x\nhttp://a.invalid/1\n#RADIOBROWSERUUID:c038a859-7be1-11e9-aa30-00000000000\"\nhttp://a.invalid/2\n" + station(3, "A", "bad") + "http://a.invalid/3\n"
		"#RADIOBROWSERUUID:c038a859-7be1-11e9-aa30-000000000004\n#EXTINF:1 tvg-id=\"own\",B\nhttp://a.invalid/4\n", Kind::Radio, "");
	CHECK(p.channels.size() == 4 && p.channels[0].id == channelId(Kind::Radio, "", "http://a.invalid/1") && p.channels[1].id == channelId(Kind::Radio, "", "http://a.invalid/2")
		&& p.channels[2].id == channelId(Kind::Radio, "", "http://a.invalid/3") && p.channels[3].id == "radio:own");

	EQ(radioBrowserList("kr"), kr);
	CHECK(radioBrowserList("uk").find("/GB?") != std::string::npos);
	CHECK(isRadioBrowser(kr) && isRadioBrowser("http://de1.api.radio-browser.info/m3u/stations/topvote") && !isRadioBrowser("https://api.radio-browser.info.evil.invalid/m3u/stations/") && !isRadioBrowser("https://xapi.radio-browser.info/m3u/stations/"));
	CHECK(mayBeList(kr) && !mayBeList("https://all.api.radio-browser.info/json/stations/bycountrycodeexact/KR") && !mayBeList("http://a.invalid/m3u/stations/x"));
	CHECK(isChannelList("#EXTM3U\n" + station(1, "A", "http://a.invalid/1"), Kind::Radio));
	auto list = [](const std::string& url) { LinkedList l; l.url = url; return l; };
	EQ(list(kr).label(), std::string("Radio Browser · 대한민국"));
	EQ(list(radioBrowserList("uk")).label(), std::string("Radio Browser · 영국"));
	EQ(list("https://de1.api.radio-browser.info/m3u/stations/bytag/jazz").label(), std::string("Radio Browser · jazz"));
	EQ(list("https://de1.api.radio-browser.info/m3u/stations/bytag/k%20pop").label(), std::string("Radio Browser"));
	for (auto& c : listedCountries(Kind::Radio)) EQ(list(radioBrowserList(c)).land(), c);
	for (auto& c : listedCountries(Kind::TV)) EQ(list(iptvOrgList(c)).land(), c);
	for (const char* u : {"https://iptv-org.github.io/iptv/index.m3u", "https://iptv-org.github.io/iptv/languages/kor.m3u", "https://iptv-org.github.io/iptv/countries/", "https://iptv-org.github.io/iptv/countries/k", "https://a.invalid/countries/kr.m3u", "https://all.api.radio-browser.info/m3u/stations/bycountrycodeexact/", "https://all.api.radio-browser.info/m3u/stations/bytag/kr", "https://iptv-org.github.io", ""})
		EQ(list(u).land(), std::string());

	// 버튼만으로: 채널 추가 → 나라별 라디오 → 대한민국
	Fixture f(0, 0);
	App& a = *f.app;
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::A, Btn::Left, Btn::B, Btn::B});
	f.press({Btn::A, Btn::Down, Btn::Down, Btn::Down, Btn::A});
	CHECK(a.modal() == Modal::Countries && a.shelf() == App::Shelf::RadioBrowser && a.modalCursor() == 0 && a.modalItems()[0] == "대한민국" && a.modalItems()[1] == "가나" && a.modalCount() > 200);
	f.press({Btn::R, Btn::R});
	EQ(a.modalItems()[a.modalCursor()], std::string("나미비아"));
	f.press({Btn::L, Btn::L});
	EQ(a.modalCursor(), 0);
	f.press({Btn::B});
	CHECK(a.modal() == Modal::Add && a.modalCursor() == 3);
	f.press({Btn::A, Btn::A});
	CHECK(f.net.url == kr && a.importing() && a.modal() == Modal::Add && a.modalCursor() == 3 && a.modalCount() == 5);
	f.net.answer(text);
	f.run(100);
	EQ(a.modalItems()[4], "Radio Browser · 대한민국\t" + tr(S::ChannelCount, 2));
	f.press({Btn::B});
	CHECK(a.modal() == Modal::None && a.tab() == Tab::Radio && a.rows().size() == 2 && f.cursorId() == "radio:c038a859-7be1-11e9-aa30-000000000001");
	CHECK(a.channels()[0].kind == Kind::Radio && a.channels()[0].land == "kr" && a.channels()[0].groupLabel() == "대한민국" && a.channels()[0].inGroup(tr(S::GroupOther)));

	// 다른 나라를 더하면 나라별로 볼 수 있고, 다시 켜도 그대로다
	f.press({Btn::X, Btn::Start, Btn::Down, Btn::Down, Btn::A, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::R, Btn::A});
	CHECK(f.net.url == radioBrowserList("gh"));
	f.net.answer("#EXTM3U\n" + station(7, "Accra", "https://a.invalid/7"));
	f.run(100);
	f.press({Btn::B});
	f.run(3000);
	f.launch();
	App& b = *f.app;
	CHECK(b.channels().size() == 3 && b.channels()[2].land == "gh" && b.state().favorites.size() == 1);
	auto& g = b.groups();
	CHECK(g.size() == 4 && g[2].name == "대한민국" && g[2].count == 2 && g[3].name == "가나" && g[3].count == 1);
	f.press({Btn::Y, Btn::Down, Btn::Down, Btn::Down, Btn::A});
	CHECK(b.groupName() == "가나" && b.rows().size() == 1 && f.cursorId() == "radio:c038a859-7be1-11e9-aa30-000000000007");
	f.press({Btn::Y, Btn::Left, Btn::A});
	CHECK(b.rows().size() == 3);

	// 방송 주소가 바뀌어도 즐겨찾기가 남는다
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::A, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::A});
	CHECK(b.importing() && f.net.url == kr);
	f.net.answer("#EXTM3U\n" + station(1, "새 이름", "https://b.invalid/new"));
	f.run(100);
	f.press({Btn::B});
	const Channel* c = b.find(b.state().favorites[0]);
	CHECK(c && c->url == "https://b.invalid/new" && c->name == "새 이름");

	// 비어 있는 목록의 주소는 방송으로 넣지 않는다
	Channel typed;
	typed.kind = Kind::TV;
	typed.url = "https://all.api.radio-browser.info/m3u/stations/bytag/none";
	CHECK(f.app->importList(Kind::TV, typed.url, "", f.now, &typed));
	f.net.answer("#EXTM3U\r\n");
	f.run(100);
	CHECK(!f.app->importing() && f.app->lists().size() == 2 && f.app->channels().size() == 2 && f.app->toast() == tr(S::ListNone));

	// 휴대폰에서 TV를 고른 채 넣어도 라디오가 된다. 0.0.15가 TV로 적어 둔 목록도 마찬가지다
	typed.url = "https://de1.api.radio-browser.info/m3u/stations/bytag/jazz";
	CHECK(f.app->importList(Kind::TV, typed.url, "", f.now, &typed));
	f.net.answer("#EXTM3U\r\n" + station(9, "Jazz", "https://a.invalid/9"));
	f.run(100);
	CHECK(f.app->lists().size() == 3 && f.app->lists().back().kind == Kind::Radio && f.app->find("radio:c038a859-7be1-11e9-aa30-000000000009"));
	std::vector<LinkedList> old;
	CHECK(readLists("{\"lists\":[{\"id\":1,\"kind\":\"tv\",\"url\":\"" + typed.url + "\"}]}", old) && old.size() == 1 && old[0].kind == Kind::Radio);

	// 0.0.15가 주소로 만든 ID로 저장한 즐겨찾기, 최근, 마지막 방송과 자리를 잇는다
	{
		Fixture e(0, 0);
		const std::string was = channelId(Kind::Radio, "", "https://a.invalid/2"), now = "radio:c038a859-7be1-11e9-aa30-000000000002", gone = channelId(Kind::Radio, "", "https://a.invalid/none");
		write(e.storage.path("radio.m3u"), "#EXTM3U\n" + station(1, "A", "https://a.invalid/1") + station(2, "B", "https://a.invalid/2"));
		State s;
		s.tab = Tab::Radio;
		s.favorites = {was, gone, now};
		s.recent = {was};
		s.last = s.tabs[(int)Tab::Radio].id = was;
		e.storage.saveState(s);
		e.launch();
		const State& n = e.app->state();
		CHECK(n.favorites == std::vector<std::string>({now, gone}) && n.recent == std::vector<std::string>({now}) && n.last == now && e.cursorId() == now);
		CHECK(e.app->playback().hasChannel() && e.app->playback().channel().id == now);
	}

	// 목록이 하나도 없을 때 받기를 그만두거나 실패하면, 고르던 쪽의 줄로 돌아간다
	for (int row : {0, 1, 2}) for (int how : {0, 1, 2})
	{
		Fixture e(0, 0);
		App& a = *e.app;
		e.press({Btn::A, Btn::Down});
		for (int i = 0; i < row; i++) e.press({Btn::Down});
		e.press({Btn::A, Btn::Down, Btn::A, Btn::Down, Btn::Down, Btn::Down});
		CHECK(a.importing() && a.modalCursor() == 4);
		if (how) e.press({Btn::A});
		if (how == 1) e.press({Btn::A}); else { e.net.fail(Err::Network); e.run(100); }
		CHECK(!a.importing() && a.modal() == Modal::Add && a.modalCount() == 4 && a.modalCursor() == 1 + row);
	}

	// 나라를 모르는 목록이나 휴대폰에서 온 같은 방송국이 앞서도 나라를 잃지 않는다
	write(f.storage.path("radio.m3u"), station(1, "내 이름", "https://b.invalid/mine"));
	f.launch();
	c = f.app->find("radio:c038a859-7be1-11e9-aa30-000000000001");
	CHECK(c && c->name == "내 이름" && c->list == 0 && c->land == "kr" && c->groupLabel() == "대한민국");
	setLang(Lang::En);
}

static void testListDialogs()
{
	// 빈 카드에서 버튼만으로: 채널 추가 → 나라 고르기 → 대한민국
	Fixture f(0, 0);
	App& a = *f.app;
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::A, Btn::Left, Btn::B, Btn::B});
	EQ((int)lang(), (int)Lang::Ko);
	f.press({Btn::A, Btn::Down, Btn::A});
	CHECK(a.modal() == Modal::Countries && a.modalCursor() == 1 && a.modalItems()[0] == tr(S::AllCountries) && a.modalItems()[1] == "대한민국" && a.modalCount() > 150);
	f.press({Btn::R});
	EQ(a.modalItems()[a.modalCursor()], std::string("가나"));
	f.press({Btn::R});
	EQ(a.modalItems()[a.modalCursor()], std::string("나미비아"));
	CHECK(a.modalTop() == a.modalCursor());
	f.press({Btn::L, Btn::L, Btn::A});
	CHECK(f.net.url == "https://iptv-org.github.io/iptv/countries/kr.m3u" && a.modal() == Modal::Add && a.modalCursor() == 1 && a.modalCount() == 5);
	f.net.got = 5 << 10;
	f.run(600);
	EQ(a.modalItems()[4], std::string("iptv-org · 대한민국\t5 KB"));
	CHECK(a.toast().empty());		// 이 창에서는 그 줄에 나온다
	f.press({Btn::Down, Btn::Down, Btn::Down, Btn::A});
	CHECK(a.modal() == Modal::List && a.modalCount() == 1 && a.modalItems()[0] == tr(S::ListStop) && a.picked());
	f.net.answer(entry("Alpha.kr@SD", "News", "알파", "https://a.invalid/1.m3u8") + entry("Beta.kr@SD", "News", "베타", "https://a.invalid/2.m3u8"));
	f.run(100);
	CHECK(a.modal() == Modal::List && a.modalCount() == 2 && a.modalItems()[0] == tr(S::Refresh) && a.picked() && a.picked()->id == 1);
	f.press({Btn::B});
	CHECK(a.modal() == Modal::Add && a.modalCursor() == 4);
	EQ(a.modalItems()[4], "iptv-org · 대한민국\t" + tr(S::ChannelCount, 2));
	f.press({Btn::B});
	CHECK(a.modal() == Modal::None && a.rows().size() == 2 && f.cursorId() == "tv:Alpha.kr@SD");
	CHECK(a.groups().size() == 2);		// 한 나라뿐이면 나라 항목은 없다

	// 새로 받기를 그만두기
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::A, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::A});
	CHECK(a.importing() && a.modal() == Modal::Add && a.modalCursor() == 4);
	f.press({Btn::A, Btn::A});
	CHECK(!a.importing() && a.lists().size() == 1 && a.toast() == tr(S::ListStopped) && a.modal() == Modal::Add);
	// 받는 동안 다른 나라를 고르면 창을 닫지 않고 알려 준다
	f.press({Btn::A, Btn::A, Btn::Up, Btn::Up, Btn::Up, Btn::A, Btn::Down, Btn::A});
	CHECK(a.importing() && a.modal() == Modal::Countries && a.toast() == tr(S::ListBusy));
	f.net.fail(Err::Network);
	f.run(100);
	CHECK(!a.importing() && a.toast() == tr(S::ListFailed) && a.modal() == Modal::Countries && a.channels().size() == 2);
	f.press({Btn::B});
	CHECK(a.modal() == Modal::Add && a.modalCursor() == 1);
	// 새 목록을 받다가 실패하면 그 목록의 창에서 나온다
	f.press({Btn::A, Btn::Up, Btn::A, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A});
	CHECK(a.modal() == Modal::List && a.picked() && a.modalCount() == 1);
	f.net.fail(Err::Network);
	f.run(100);
	CHECK(a.modal() == Modal::Add && a.toast() == tr(S::ListFailed));

	// 지우기: 취소에 초점, 터치로도
	f.press({Btn::Down, Btn::Down, Btn::A, Btn::Down, Btn::A});
	CHECK(a.modal() == Modal::DropList && a.asking() && a.modalCursor() == 0);
	f.press({Btn::A});
	CHECK(a.modal() == Modal::Add && a.modalCursor() == 4 && a.lists().size() == 1);
	f.tapRect(lay::modalRow(4));
	f.tapRect(lay::modalRow(1));
	CHECK(a.modal() == Modal::DropList);
	f.tapRect(lay::confirm(1));
	CHECK(a.lists().empty() && a.emptyLibrary() && a.modal() == Modal::Add && a.modalCount() == 4);
	f.tapRect(lay::modalClose());
	CHECK(a.modal() == Modal::None);
	f.tapRect(lay::empty(0));
	f.tapRect(lay::modalRow(1));
	f.tapRect(lay::modalClose());		// 한 단계씩 돌아간다
	CHECK(a.modal() == Modal::Add);
	f.press({Btn::B});
	setLang(Lang::En);
}

// Free-TV writes the country as the group, no feed after the ID, and circled letters after the name
static std::string free(const std::string& id, const std::string& name, const std::string& url, const std::string& group = "Korea")
{
	return "#EXTINF:-1 tvg-name=\"x\" tvg-logo=\"https://logo.invalid/a.png\" tvg-id=\"" + id + "\" tvg-country=\"KR\" group-title=\"" + group + "\"," + name + "\n" + url + "\n";
}

static void testFreeTv()
{
	setLang(Lang::Ko);
	const std::string all = "https://raw.githubusercontent.com/Free-TV/IPTV/master/playlist.m3u8", kr = "https://raw.githubusercontent.com/Free-TV/IPTV/master/playlists/playlist_korea.m3u8";
	for (const char* u : {"https://github.com/Free-TV/IPTV", "https://github.com/Free-TV/IPTV/", "https://www.github.com/free-tv/iptv?tab=readme-ov-file", "https://github.com/Free-TV/IPTV/blob/master/playlist.m3u8"}) EQ(listAddress(u), all);
	EQ(freeTvList(""), all);
	EQ(freeTvList("kr"), kr);
	CHECK(mayBeList(all) && mayBeList(kr) && isFreeTv(kr) && !mayBeList("https://raw.githubusercontent.com/other/IPTV/master/playlist.m3u8"));
	for (const char* u : {"https://raw.githubusercontent.com/Free-TV2/IPTV/master/a.m3u8", "https://raw.githubusercontent.com.evil.invalid/Free-TV/IPTV/a.m3u8", "http://a.invalid/?https://raw.githubusercontent.com/Free-TV/IPTV/", ""}) CHECK(!isFreeTv(u));
	auto list = [](const std::string& url) { LinkedList l; l.url = url; return l; };
	EQ(list(all).label(), std::string("Free-TV · 모든 나라"));
	EQ(list(kr).label(), std::string("Free-TV · 대한민국"));
	EQ(list("https://raw.githubusercontent.com/Free-TV/IPTV/master/playlists/playlist_zz_news_en.m3u8").label(), std::string("Free-TV · zz_news_en"));
	auto lands = freeTvCountries();
	CHECK(lands.size() > 80 && lands[0] == "kr" && std::is_sorted(lands.begin(), lands.end(), countryBefore));
	for (auto& c : lands) { EQ(list(freeTvList(c)).land(), c); std::string up = c; for (char& x : up) x -= 32; CHECK(countryName(c) != up); }
	EQ(list(all).land(), std::string());

	auto tidy = [](const std::string& name, const std::string& group) { Channel c; c.name = name; c.group = group; tidyFreeTv(c); return c.name + "|" + c.group + "|" + c.land; };
	EQ(tidy("EBS 1 Ⓢ", "Korea"), std::string("EBS 1||kr"));
	EQ(tidy("L'Équipe ⒹⒼ", "France"), std::string("L'Équipe [Geo-blocked]||fr"));
	EQ(tidy("NHK", "日本 / Japan"), std::string("NHK||jp"));
	EQ(tidy("BBC", "United Arab Emirates") + tidy("Ⓢ", "UK"), std::string("BBC||ae||uk"));
	EQ(tidy("Film", "VOD Italy") + tidy("한", ""), std::string("Film|VOD Italy|한||"));

	// pages of video sites: left out of downloaded lists only
	for (const char* u : {"https://www.youtube.com/@x/live", "https://youtu.be/x", "http://TWITCH.tv/x", "https://www.dailymotion.com/video/x"}) CHECK(isVideoPage(u));
	for (const char* u : {"https://notyoutube.com/x", "https://a.invalid/youtube.com/x.m3u8", "youtube.com", "https://youtube.com.evil.invalid/", ""}) CHECK(!isVideoPage(u));
	const std::string page = free("A.kr", "A Ⓨ", "https://www.youtube.com/@a/live") + free("A.kr", "A", "https://a.invalid/a.m3u8");
	EQ(parseM3u(page, Kind::TV, "tv.m3u").channels[0].url, std::string("https://www.youtube.com/@a/live"));
	ParseResult p = parseM3u(page, Kind::TV, "", true);
	CHECK(p.channels.size() == 1 && p.channels[0].url == "https://a.invalid/a.m3u8" && p.errors == 1 && p.duplicates == 0);

	// 버튼만으로: 채널 추가 → Free-TV → 대한민국
	Fixture f(0, 0);
	App& a = *f.app;
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::A, Btn::Left, Btn::B, Btn::B});
	f.press({Btn::A, Btn::Down, Btn::Down, Btn::A});
	CHECK(a.modal() == Modal::Countries && a.shelf() == App::Shelf::FreeTv && a.modalCursor() == 1 && a.modalItems()[0] == tr(S::AllCountries) && a.modalItems()[1] == "대한민국" && a.modalCount() == (int)lands.size() + 1);
	f.press({Btn::A});
	CHECK(f.net.url == kr && a.modal() == Modal::Add && a.modalCursor() == 2);
	f.net.answer(free("EBS1.kr", "EBS 1 Ⓢ", "https://a.invalid/1.m3u8") + free("", "KNN Ⓖ", "https://a.invalid/2.m3u8") + free("MBC.kr", "MBC Ⓨ", "https://www.youtube.com/@mbc/live"));
	f.run(100);
	CHECK(a.lists().size() == 1 && a.lists()[0].kind == Kind::TV && a.channels().size() == 2 && a.channels()[0].name == "EBS 1" && a.channels()[1].name == "KNN [Geo-blocked]");
	CHECK(a.channels()[1].land == "kr" && a.channels()[1].groupLabel() == "대한민국" && a.imported().text.find(tr(S::WebSkipped, 1)) != std::string::npos);
	f.press({Btn::B});
	f.run(2000);
	f.launch();		// the same after starting again
	CHECK(f.app->channels().size() == 2 && f.app->channels()[0].name == "EBS 1" && f.app->channels()[0].land == "kr");
	setLang(Lang::En);
}

// The same channel on two lists shows once, and the hidden copy's address is kept for when the first one doesn't open
static void testTwins()
{
	const std::string org = iptvOrgList("kr"), fre = freeTvList("kr");
	const std::string A = entry("Alpha.kr@SD", "News", "Alpha", "https://a.invalid/1.m3u8") + entry("Beta.kr@SD", "News", "Beta", "https://a.invalid/2.m3u8") + entry("Beta.kr@HD", "News", "Beta HD", "https://a.invalid/3.m3u8") + entry("Gamma.kr@SD", "News", "Gamma", "https://a.invalid/4.m3u8");
	const std::string B = free("ALPHA.kr", "Alpha", "http://b.invalid/1.m3u8") + free("Other.kr", "Same address", "http://a.invalid/2.m3u8") + free("", "Same address, no ID", "https://a.invalid/4.m3u8/") + free("Delta.kr", "Delta", "https://b.invalid/5.m3u8");
	auto get = [](Fixture& f, const std::string& url, const std::string& text) { CHECK(f.app->importList(Kind::TV, url, "", f.now)); f.net.answer(text); f.run(100); };
	auto ids = [](Fixture& f) { std::string s; for (auto& c : f.app->channels()) s += c.id.substr(3, c.id[3] == '#' ? 1 : std::string::npos) + " "; return s; };

	Fixture f(0, 0);
	get(f, org, A);
	EQ(ids(f), std::string("Alpha.kr@SD Beta.kr@SD Beta.kr@HD Gamma.kr@SD "));
	CHECK(f.app->hiddenIn(1) == 0 && f.app->toast().find(tr(S::ListTwins, 3)) == std::string::npos);
	get(f, fre, B);
	EQ(ids(f), std::string("Alpha.kr@SD Beta.kr@SD Beta.kr@HD Gamma.kr@SD Delta.kr "));
	CHECK(f.app->hiddenIn(1) == 0 && f.app->hiddenIn(2) == 3 && f.app->listSize(2) == 4 && f.app->toast().find(tr(S::ListTwins, 3)) != std::string::npos);
	const Channel* alpha = f.app->find("tv:Alpha.kr@SD");
	CHECK(alpha && alpha->spare.size() == 1 && alpha->spare[0].url == "http://b.invalid/1.m3u8" && f.app->find("tv:Gamma.kr@SD")->number == 4);

	// the first list goes: its favorite moves to the other list's copy, and the cursor and the last channel with it
	f.press({Btn::X, Btn::A});
	f.playing();
	f.press({Btn::Select});
	CHECK(f.app->state().favorites == std::vector<std::string>({"tv:Alpha.kr@SD"}));
	CHECK(f.app->dropList(1, f.now));
	EQ(ids(f), std::string("ALPHA.kr Other.kr # Delta.kr "));
	CHECK(f.app->favorite("tv:ALPHA.kr") && f.app->state().favorites.size() == 1 && f.app->state().last == "tv:ALPHA.kr" && f.cursorId() == "tv:ALPHA.kr" && f.app->hiddenIn(2) == 0);
	CHECK(f.st() == PlayState::Playing);
	// and comes back behind it: now the ID without a feed stands for every feed
	get(f, org, A);
	EQ(ids(f), std::string("ALPHA.kr Other.kr # Delta.kr Beta.kr@HD "));
	CHECK(f.app->hiddenIn(3) == 3 && f.app->favorite("tv:ALPHA.kr"));
	f.run(2000);
	f.launch();
	EQ(ids(f), std::string("ALPHA.kr Other.kr # Delta.kr Beta.kr@HD "));

	// saved IDs of a copy that is hidden from the start, both of them in favorites
	{
		State s = f.app->state();
		s.favorites = {"tv:Alpha.kr@SD", "tv:ALPHA.kr", "tv:gone"};
		s.recent = {"tv:Gamma.kr@SD"};
		f.storage.saveState(s);
		f.launch();
		CHECK(f.app->state().favorites == std::vector<std::string>({"tv:ALPHA.kr", "tv:gone"}) && f.app->state().recent.size() == 1 && f.app->find(f.app->state().recent[0]));
	}

	// The user's own channel always stays and hides the lists' copies. Two feeds of one station are two channels, and so are TV and radio
	Fixture g(0, 0);
	write(g.storage.path("tv.m3u"), entry("mine", "", "Mine", "https://a.invalid/1.m3u8") + entry("mine2", "", "Mine again", "https://a.invalid/1.m3u8") + entry("Beta.kr", "", "My Beta", "https://c.invalid/b.m3u8"));
	write(g.storage.path("radio.m3u"), entry("Gamma.kr", "", "Radio", "https://a.invalid/4.m3u8"));
	g.launch();
	get(g, org, A);
	EQ(ids(g), std::string("mine mine2 Beta.kr io:Gamma.kr Gamma.kr@SD "));
	get(g, iptvOrgList(""), entry("Gamma.kr@HD", "", "Gamma HD", "https://a.invalid/44.m3u8") + entry("Gamma.kr@SD", "", "Gamma", "https://a.invalid/4.m3u8"));
	EQ(ids(g), std::string("mine mine2 Beta.kr io:Gamma.kr Gamma.kr@SD Gamma.kr@HD "));
	CHECK(g.app->hiddenIn(1) == 3 && g.app->hiddenIn(2) == 1 && g.app->find("tv:Gamma.kr@SD")->spare.empty() && g.app->find("tv:Beta.kr")->spare.size() == 2);
}

// Some channels of Free-TV have no ID. Then the same name in the same country is the same channel
static void testTwinNames()
{
	Fixture f(0, 0);
	auto get = [&](const std::string& url, const std::string& text) { CHECK(f.app->importList(Kind::TV, url, "", f.now)); f.net.answer(text); f.run(100); };
	get(iptvOrgList(""), entry("Canale7.it@SD", "", "Canale 7 (480p) [Not 24/7]", "https://a.invalid/1") + entry("InterPlus.it@SD", "", "Inter+ (720p)", "https://a.invalid/2") + entry("Bari.it@SD", "", "Rete (Bari)", "https://a.invalid/3")
		+ entry("Canale7.kr@SD", "", "Canale 9", "https://a.invalid/4") + entry("Canale5.it@SD", "", "Canale 5", "https://a.invalid/5") + entry("KBS.kr@SD", "", "한국방송 (1080p)", "https://a.invalid/6"));
	const std::string it = "Italy";
	get(freeTvList(""), free("", "Canale 7 Ⓖ", "https://b.invalid/1", it) + free("", "Inter", "https://b.invalid/2", it) + free("", "Rete", "https://b.invalid/3", it) + free("", "Canale 9", "https://b.invalid/4", it)
		+ free("Canale.5.it", "Canale Cinque", "https://b.invalid/5", it) + free("Other.it", "Canale 7", "https://b.invalid/6", it) + free("", "한국방송", "https://b.invalid/7") + free("", "+", "https://b.invalid/8", it) + free("", "...", "https://b.invalid/9", it) + free("", "???", "https://b.invalid/10", it));
	std::string s;
	for (auto& c : f.app->channels()) if (c.list == 2) s += c.name + "|";
	EQ(s, std::string("Inter|Rete|Canale 9|Canale 7|+|...|???|"));
	CHECK(f.app->hiddenIn(2) == 3 && f.app->find("tv:Canale7.it@SD")->spare[0].url == "https://b.invalid/1");
	// the other way around: a channel with an ID behind one without
	CHECK(f.app->dropList(1, f.now));
	get(iptvOrgList(""), entry("Canale7.it@SD", "", "Canale 7 (480p)", "https://a.invalid/1") + entry("Rai.it@SD", "", "Rai", "https://a.invalid/2"));
	CHECK(f.app->hiddenIn(3) == 1 && f.app->find("tv:Rai.it@SD") && !f.app->find("tv:Canale7.it@SD"));
}

static void testSpareAddress()
{
	Fixture f(0, 0);
	auto get = [&](const std::string& url, const std::string& text) { CHECK(f.app->importList(Kind::TV, url, "", f.now)); f.net.answer(text); f.run(100); };
	get(iptvOrgList("kr"), "#EXTINF:-1 tvg-id=\"A.kr@SD\" http-referrer=\"https://r.invalid/\",A\nhttps://a.invalid/1\n" + entry("B.kr@SD", "", "B", "https://a.invalid/2"));
	get(freeTvList("kr"), free("A.kr", "A", "https://b.invalid/1"));
	const Playback& p = f.app->playback();
	auto fail = [&](Err e) { f.player.push(PlayerEvent::Error, f.player.last(), e); f.run(50); };
	auto opened = [&] { return f.player.opened.size(); };

	// refused: the other address at once, and the channel stays the same one
	f.press({Btn::A});
	EQ(f.player.url, std::string("https://a.invalid/1"));
	fail(Err::Denied);
	CHECK(f.st() == PlayState::Connecting && f.player.url == "https://b.invalid/1" && p.channel().id == "tv:A.kr@SD" && f.app->screen() == Screen::Player);
	size_t n = opened();
	f.press({Btn::Select, Btn::A});		// choosing the same channel while it connects doesn't start over
	EQ(opened(), n);
	f.playing();
	CHECK(f.st() == PlayState::Playing && f.app->state().recent[0] == "tv:A.kr@SD");
	f.press({Btn::Select, Btn::A});
	EQ(opened(), n);
	// it stalls after playing: the address that worked is tried again
	f.run(10100);
	CHECK(f.st() == PlayState::Waiting);
	f.run(2000);
	CHECK(f.st() == PlayState::Connecting && f.player.url == "https://b.invalid/1" && p.retry() == 1);
	f.playing();
	// asked for again by the user: from the first address
	f.press({Btn::A, Btn::A});
	EQ(f.player.url, std::string("https://a.invalid/1"));

	// no answer: 12 seconds, then the other one, and only that one is repeated
	f.run(12100);
	CHECK(f.st() == PlayState::Connecting && f.player.url == "https://b.invalid/1");
	n = opened();
	fail(Err::Network); f.run(2100); fail(Err::Network); f.run(5100); fail(Err::Network);
	CHECK(f.st() == PlayState::Failed && p.error() == Err::Network && opened() == n + 2 && f.player.url == "https://b.invalid/1");
	f.run(20000);
	EQ(opened(), n + 2);

	// played, then the first address is gone for good: its retries come first
	f.press({Btn::A});
	f.playing();
	fail(Err::Ended); f.run(2100);
	EQ(f.player.url, std::string("https://a.invalid/1"));
	fail(Err::Network); f.run(5100);
	EQ(f.player.url, std::string("https://a.invalid/1"));
	fail(Err::Network);
	CHECK(f.st() == PlayState::Connecting && f.player.url == "https://b.invalid/1");

	// a speaker problem is not the address's fault, and cancelling ends it
	f.press({Btn::B, Btn::A});
	EQ(f.player.url, std::string("https://a.invalid/1"));
	n = opened();
	fail(Err::Audio);
	f.run(8000);
	CHECK(f.st() == PlayState::Failed && opened() == n);
	f.press({Btn::A});
	f.press({Btn::B});
	f.run(20000);
	CHECK(f.st() == PlayState::Stopped && opened() == n + 1);

	// the channel without another address behaves as before, and a list that is deleted takes its address along
	f.press({Btn::A});
	f.press({Btn::R});
	EQ(f.player.url, std::string("https://a.invalid/2"));
	fail(Err::NotFound);
	CHECK(f.st() == PlayState::Failed);
	CHECK(f.app->dropList(2, f.now));
	f.press({Btn::L});
	EQ(f.player.url, std::string("https://a.invalid/1"));
	fail(Err::NotFound);
	CHECK(f.st() == PlayState::Failed);
}

static void testListsByPhone()
{
	Fixture f(2, 0);
	App& a = *f.app;
	PhonePage page;
	const std::string code = "abcd2345", url = "https://iptv-org.github.io/iptv/index.m3u";
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::A, Btn::A});
	auto get = [&] { HttpRequest r; r.method = "GET"; r.path = "/" + code; f.now += 50; return page.answer(a, code, r, f.now); };
	auto send = [&](const char* what, std::initializer_list<std::pair<const char*, std::string>> v) {
		HttpRequest r;
		r.method = "POST"; r.path = "/" + code + "/" + what; r.type = "multipart/form-data; boundary=XX";
		for (auto& p : v) r.body += std::string("--XX\r\nContent-Disposition: form-data; name=\"") + p.first + "\"\r\n\r\n" + p.second + "\r\n";
		r.body += "--XX--\r\n";
		f.now += 50;
		return page.answer(a, code, r, f.now);
	};
	auto has = [](const HttpReply& r, const std::string& s) { return r.body.find(s) != std::string::npos; };

	// 사용자가 넣은 바로 그 주소. 라디오를 골랐어도 TV로 넣는다
	EQ(send("add", {{"kind", "radio"}, {"url", " " + url + "\n"}, {"name", ""}, {"group", ""}}).status, 303);
	CHECK(a.importing() && f.net.url == url);
	f.net.got = 2 << 20;
	HttpReply r = get();
	CHECK(has(r, "http-equiv=\"refresh\"") && has(r, "2.0 MB") && !has(r, "<textarea") && has(r, "/stop\""));
	CHECK(has(get(), "http-equiv=\"refresh\""));
	f.net.answer(worldList());
	f.run(100);
	r = get();
	CHECK(!has(r, "http-equiv=\"refresh\"") && has(r, htmlText(tr(S::ListDone, "5", a.lists()[0].label()))) && has(r, htmlText(tr(S::WebSkipped, 1))) && !has(r, "note bad"));
	CHECK(has(r, htmlText(tr(S::WebLists, 1))) && !has(r, "Echo") && has(r, htmlText(tr(S::WebCard, 2))) && !has(r, url));
	CHECK(!has(get(), "class=\"note"));		// 결과는 한 번만
	EQ(a.channels().size(), (size_t)7);

	// 받지 못하면 적은 것을 돌려준다
	EQ(send("add", {{"kind", "tv"}, {"url", "http://b.invalid/my.m3u"}, {"name", "거실 목록"}}).status, 303);
	f.net.fail(Err::NotFound);
	f.run(100);
	r = get();
	CHECK(has(r, "note bad") && has(r, htmlText(tr(S::ListNotFound))) && has(r, "http://b.invalid/my.m3u") && has(r, "거실 목록"));
	CHECK(!has(get(), "거실 목록"));

	// 방송 하나의 .m3u는 지금까지처럼 채널 하나로 넣는다. 글이 아니라 방송이 바로 와도 그렇다
	send("add", {{"kind", "radio"}, {"url", "http://b.invalid/fm.m3u"}, {"name", "바나나 FM"}});
	f.net.answer("#EXTM3U\n#EXTINF:-1,FM\nhttp://b.invalid/1\n#EXTINF:-1,FM\nhttp://b.invalid/2\n");
	f.run(100);
	r = get();
	CHECK(has(r, htmlText(tr(S::PhoneAdded, "바나나 FM"))) && !has(r, "note bad") && a.lists().size() == 1 && a.channels().size() == 8);
	CHECK(read(f.storage.path("phone-radio.m3u")).find("http://b.invalid/fm.m3u") != std::string::npos);
	send("add", {{"kind", "radio"}, {"url", "http://b.invalid/raw.m3u"}, {"name", "Raw"}});
	IFetcher::Result raw;
	raw.binary = true;
	f.net.q.push_back({raw, ""});
	f.run(100);
	CHECK(has(get(), htmlText(tr(S::PhoneAdded, "Raw"))) && a.channels().size() == 9);
	send("add", {{"kind", "radio"}, {"url", "http://b.invalid/raw.m3u"}});
	f.net.answer("http://b.invalid/1");
	f.run(100);
	CHECK(has(get(), htmlText(tr(S::WebDup, "Raw"))) && a.channels().size() == 9);

	// 소개 페이지의 주소, 목록 칸에 붙여넣은 주소
	send("add", {{"kind", "tv"}, {"url", "https://github.com/iptv-org/iptv"}});
	CHECK(a.importing() && f.net.url == url && a.incoming().id == 1);
	send("stop", {});
	CHECK(!a.importing() && has(get(), htmlText(tr(S::ListStopped))));
	EQ(send("list", {{"kind", "tv"}, {"text", "https://iptv-org.github.io/iptv/countries/jp.m3u"}}).status, 303);
	CHECK(a.importing() && f.net.url == "https://iptv-org.github.io/iptv/countries/jp.m3u");
	CHECK(has(send("add", {{"kind", "tv"}, {"url", "http://b.invalid/other.m3u"}}), htmlText(tr(S::ListBusy))));
	f.net.answer(entry("Gamma.jp@SD", "Kids", "ガンマ", "https://a.invalid/3.m3u8"));
	f.run(100);
	get();
	CHECK(a.lists().size() == 2 && a.channels().size() == 9);		// 이미 있는 채널은 한 번만 보인다

	// 새로 받기와 지우기
	EQ(send("refresh", {{"id", "2"}}).status, 303);
	CHECK(a.importing() && a.incoming().id == 2);
	f.net.answer(entry("Gamma.jp@SD", "Kids", "ガンマ", "https://a.invalid/3.m3u8") + entry("New.jp@SD", "Kids", "新", "https://a.invalid/9.m3u8"));
	f.run(100);
	CHECK(has(get(), "note") && a.channels().size() == 10);
	std::string gone = a.lists()[1].label();
	send("drop", {{"id", "2"}});
	CHECK(has(get(), htmlText(tr(S::ListDeleted, gone))) && a.lists().size() == 1 && a.channels().size() == 9);
	for (const char* id : {"2", "", "x", "-1"}) { send("drop", {{"id", id}}); send("refresh", {{"id", id}}); }
	CHECK(a.lists().size() == 1 && !a.importing());
	// 기기에서 창을 닫으면 방금 넣은 것이 보인다
	f.press({Btn::B});
	CHECK(a.modal() == Modal::None && a.channels().size() == 9);
}

static void testListPlayed()
{
	// 목록의 주소를 채널 하나로 넣어 두었던 경우: 재생하면 목록으로 바뀐다
	Fixture f(2, 0);
	App* a = f.app.get();
	const std::string url = "https://iptv-org.github.io/iptv/index.m3u";
	auto put = [&] { Channel c; c.url = url; c.id = channelId(c.kind, "", url); f.app->addChannels({c}, f.now); return c.id; };
	std::string id = put();
	f.press({Btn::Down, Btn::Down, Btn::X, Btn::A});
	EQ(f.player.opened.back().second, id);
	f.player.push(PlayerEvent::Error, f.player.last(), Err::List);
	f.run(100);
	CHECK(f.st() == PlayState::Failed && a->playback().retry() == 0 && a->importing() && f.net.url == url && a->screen() == Screen::Player);
	EQ(a->status(), std::string(tr(S::ErrList)));
	f.net.answer(worldList());
	f.run(100);
	CHECK(f.st() == PlayState::Idle && a->screen() == Screen::List && a->channels().size() == 7 && !a->find(id) && a->lists().size() == 1);
	CHECK(f.cursorId() == "tv:Alpha.kr@SD" && a->state().favorites.empty() && read(f.storage.path("phone-tv.m3u")) == "#EXTM3U\n");
	f.press({Btn::A});
	EQ(f.player.url, std::string("https://a.invalid/1.m3u8"));
	f.playing();

	// 그사이 다른 방송을 고르면 그 방송을 방해하지 않는다. 사용자의 파일에 적힌 것은 파일을 바꾸지 않는다
	write(f.storage.path("tv.m3u"), list("t", 2) + "#EXTINF:-1,목록\n" + url + "\n");
	f.launch();
	a = f.app.get();
	const std::string mine = read(f.storage.path("tv.m3u"));
	f.press({Btn::Up, Btn::Up, Btn::Up, Btn::Up, Btn::Up, Btn::Up, Btn::Up, Btn::Down, Btn::Down, Btn::A});
	EQ(f.player.opened.back().second, id);
	f.player.push(PlayerEvent::Error, f.player.last(), Err::List);
	f.run(100);
	CHECK(a->importing() && a->incoming().id == 1);
	f.press({Btn::Select, Btn::Up, Btn::A});
	f.playing();
	f.net.answer(worldList());
	f.run(100);
	CHECK(f.st() == PlayState::Playing && a->playback().channel().id == "tv:t2" && a->screen() == Screen::Player && a->lists().size() == 1);
	EQ(read(f.storage.path("tv.m3u")), mine);
	// 받지 못하면 실패한 채로 이유를 보여 준다
	f.press({Btn::R});
	EQ(f.player.opened.back().second, id);
	f.player.push(PlayerEvent::Error, f.player.last(), Err::List);
	f.run(50);
	f.net.fail(Err::Network);
	f.run(100);
	CHECK(f.st() == PlayState::Failed && a->toast() == tr(S::ListFailed) && a->find(id));
}

// 목록을 받는 동안 사용자가 다른 일을 하는 경우
static void testListMeanwhile()
{
	const std::string url = "https://iptv-org.github.io/iptv/index.m3u";
	Fixture f(3, 2);
	App& a = *f.app;
	auto begin = [&](const std::string& u) { CHECK(a.importList(Kind::TV, u, "", f.now)); };
	auto end = [&](const std::string& text) { f.net.answer(text); f.run(100); };
	begin(url);
	end(worldList());
	EQ(a.channels().size(), (size_t)10);

	// 검색과 그룹 창이 열려 있으면 닫은 뒤에 바꾼다. 줄이 가리키는 채널이 그사이 달라지지 않는다
	f.press({Btn::Start, Btn::A});
	f.tapRect(lay::findKey(a.modalRows(), (int)a.finder().keys().find(U'E')));
	CHECK(a.modal() == Modal::Search && a.finder().text() == "E" && !a.finder().found().empty());
	size_t hits = a.finder().found().size();
	begin(url);
	end(entry("Only.kr@SD", "Solo", "Only", "https://a.invalid/only"));
	CHECK(a.importing() && a.channels().size() == 10 && a.finder().found().size() == hits);
	f.press({Btn::B});
	f.run(100);
	CHECK(!a.importing() && a.modal() == Modal::None && a.channels().size() == 6 && a.lists().size() == 1);
	f.press({Btn::Y, Btn::Down});
	std::string group = a.groupName();
	begin(url);
	end(worldList());
	CHECK(a.importing() && a.modal() == Modal::Groups && a.channels().size() == 6);
	f.press({Btn::A});
	f.run(100);
	CHECK(!a.importing() && a.channels().size() == 10 && a.groupName() != group && a.groupName() == a.groups()[1].name && a.modal() == Modal::None);

	// 새로 받은 뒤 창을 닫아도 보던 탭, 그룹, 커서가 그대로다
	std::string at = f.cursorId();
	group = a.groupName();
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::A, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::A});
	CHECK(a.importing() && a.modal() == Modal::Add);
	end(worldList());
	CHECK(!a.importing());
	f.press({Btn::B});
	CHECK(a.modal() == Modal::None && f.cursorId() == at && a.groupName() == group);

	// 새 목록의 줄에 커서가 있는데 받지 못하면 있는 줄로 돌아온다
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::A, Btn::Down, Btn::A, Btn::Down, Btn::A, Btn::Down, Btn::Down, Btn::Down, Btn::Down});
	CHECK(a.importing() && a.modal() == Modal::Add && a.modalCursor() == 5 && a.modalCount() == 6);
	f.net.fail(Err::Network);
	f.run(100);
	CHECK(a.modal() == Modal::Add && a.modalCursor() == 4 && a.modalCount() == 5);
	f.press({Btn::Up, Btn::Up, Btn::Up, Btn::A, Btn::Down, Btn::A, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A});
	CHECK(a.modal() == Modal::List && a.picked() && a.importing());
	a.suspend(f.now);
	CHECK(!a.importing() && a.modal() == Modal::Add && a.modalCursor() == 4);
	f.press({Btn::A});
	CHECK(a.modal() == Modal::List && a.picked() && a.picked()->id == 1);
	f.press({Btn::B, Btn::B});

	// 재생하다 목록인 것을 안 뒤 다른 탭을 보고 있으면 그 자리를 지킨다
	Channel c;
	c.url = "http://b.invalid/more.m3u";
	c.id = channelId(c.kind, "", c.url);
	a.addChannels({c}, f.now);
	f.press({Btn::Start, Btn::B, Btn::A});		// 창을 닫으면 방금 넣은 채널에 커서가 간다
	EQ(f.player.opened.back().second, c.id);
	f.player.push(PlayerEvent::Error, f.player.last(), Err::List);
	f.run(100);
	CHECK(a.importingCurrent());
	f.press({Btn::Select, Btn::R, Btn::Down});
	CHECK(a.tab() == Tab::Radio && f.cursorId() == "radio:r2");
	end(entry("Zed.fr@SD", "News", "Zed", "https://z.invalid/z") + entry("Yot.fr@SD", "News", "Yot", "https://z.invalid/y"));
	CHECK(!a.importing() && !a.importingCurrent() && a.tab() == Tab::Radio && f.cursorId() == "radio:r2" && a.find("tv:Zed.fr@SD") && !a.find(c.id) && !a.playback().hasChannel());

	// 휴대폰에서: 추가를 두 번 눌러도 기다리는 페이지로 간다. 창을 닫은 뒤에 들어온 방송 하나는 커서를 옮기지 않는다
	PhonePage page;
	auto post = [&](const char* what, std::initializer_list<std::pair<const char*, std::string>> v) {
		HttpRequest r;
		r.method = "POST"; r.path = std::string("/abcd2345/") + what; r.type = "multipart/form-data; boundary=XX";
		for (auto& p : v) r.body += std::string("--XX\r\nContent-Disposition: form-data; name=\"") + p.first + "\"\r\n\r\n" + p.second + "\r\n";
		r.body += "--XX--\r\n";
		return page.answer(a, "abcd2345", r, f.now += 50);
	};
	auto get = [&] { HttpRequest r; r.method = "GET"; r.path = "/abcd2345"; return page.answer(a, "abcd2345", r, f.now += 50).body; };
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::A, Btn::A});
	int started = f.net.started;
	for (int i = 0; i < 2; i++) EQ(post("add", {{"kind", "tv"}, {"url", "http://b.invalid/two.m3u"}}).status, 303);
	CHECK(f.net.started == started + 1 && get().find("note bad") == std::string::npos);
	// 이름이 UTF-8이 아닌 채널도 넣고, 뺐다고 말하지 않는다
	end("#EXTINF:-1 tvg-id=\"K.kr@SD\" group-title=\"G\",\xB9\xD9\nhttp://b.invalid/k\n#EXTINF:-1 tvg-id=\"L.kr@SD\" group-title=\"G\",L\nrtmp://b.invalid/l\n" + entry("M.kr@SD", "G", "M", "http://b.invalid/m1") + entry("M.kr@SD", "G", "M HD", "http://b.invalid/m2"));
	std::string body = get();
	CHECK(a.find("tv:K.kr@SD") && body.find(htmlText(tr(S::WebSkipped, 1))) != std::string::npos && body.find(htmlText(tr(S::BadUtf8))) != std::string::npos && body.find(htmlText(tr(S::WebRepeat, 1))) != std::string::npos);
	post("add", {{"kind", "radio"}, {"url", "http://b.invalid/one.m3u"}, {"name", "One"}});
	f.press({Btn::B});
	CHECK(a.importing() && a.modal() == Modal::None && a.tab() == Tab::TV);
	end("http://b.invalid/stream");
	CHECK(!a.importing() && a.find(channelId(Kind::Radio, "", "http://b.invalid/one.m3u")));
	f.press({Btn::Y, Btn::Down, Btn::A});
	CHECK(a.tab() == Tab::TV);

	// 받은 목록에 있는 채널을 직접 넣으면 사용자의 것이 되고, 그 목록을 지워도 남는다
	Channel mine;
	mine.url = "https://mine.invalid/alpha";
	mine.name = "내 알파";
	mine.id = "tv:Alpha.kr@SD";
	App::Added r = a.addChannels({mine}, f.now);
	CHECK(r.added == 1 && a.find(mine.id)->url == mine.url && a.isAdded(*a.find(mine.id)));
	Channel same;
	same.url = "https://a.invalid/5.m3u8";
	same.id = channelId(same.kind, "", same.url);
	r = a.addChannels({same}, f.now);
	CHECK(r.added == 1 && a.find("tv:Echo.us@SD")->name == "Echo" && a.isAdded(*a.find("tv:Echo.us@SD")));
	r = a.addChannels({same}, f.now);
	CHECK(r.added == 0 && r.same == 1);
	while (!a.lists().empty()) CHECK(a.dropList(a.lists()[0].id, f.now));
	CHECK(a.find("tv:Echo.us@SD") && a.find(mine.id)->name == "내 알파" && !a.find("tv:Beta.kr@HD"));
}

static void testBigList()
{
	// 만 개가 넘는 목록에서도 버튼 하나에 걸리는 시간이 짧아야 한다
	static const char* const lands[] = {"us", "in", "ru", "kr", "jp", "cn", "fr", "de", "br", "uk"};
	std::string text = "#EXTM3U\n";
	for (int i = 0; i < 11500; i++)
		text += entry("Channel" + std::to_string(i) + "." + lands[i % 10] + "@SD", (i % 3 ? "News;G" : "G") + std::to_string(i % 97), "Channel " + std::to_string(i) + " (720p)", "https://cdn" + std::to_string(i % 50) + ".invalid/live/" + std::to_string(i) + "/index.m3u8");
	Fixture f(5, 3);
	auto clock = [] { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; };
	std::string said;
	double worst = 0;
	auto time = [&](const char* what, bool button, const std::function<void()>& go) {
		double t = clock();
		go();
		t = clock() - t;
		char s[80];
		snprintf(s, sizeof s, "%s%s %.1f", said.empty() ? "" : ", ", what, t);
		said += s;
		if (button) worst = std::max(worst, t);
	};
	CHECK(f.app->importList(Kind::TV, "http://b.invalid/big.m3u", "", f.now));
	f.net.answer(text);
	time("읽고 저장", false, [&] { f.run(50); });
	EQ(f.app->rows().size(), (size_t)11505);
	time("그룹 창", true, [&] { f.press({Btn::Y}); f.app->modalItems(); });
	time("나라 고르기", true, [&] { f.press({Btn::R, Btn::A}); });
	EQ(f.app->rows().size(), (size_t)1150);
	f.press({Btn::Y, Btn::Left, Btn::Left, Btn::Left, Btn::Left, Btn::Left, Btn::Left, Btn::Left, Btn::Left, Btn::Left, Btn::Left, Btn::Left, Btn::Left, Btn::Left, Btn::Left, Btn::Left, Btn::Left, Btn::Left, Btn::A});
	EQ(f.app->rows().size(), (size_t)11505);
	time("재생", true, [&] { f.press({Btn::Right, Btn::A}); });
	time("첫 출력", true, [&] { f.playing(); f.app->canStep(); f.app->orderIndex(); });
	time("다음 채널", true, [&] { f.press({Btn::R}); f.app->canStep(); });
	time("즐겨찾기", true, [&] { f.press({Btn::X}); });
	time("검색 열기", true, [&] { f.press({Btn::Start, Btn::A}); });
	time("검색 한 글자", true, [&] { f.press({Btn::A}); });
	f.app->shutdown();
	time("다시 켜기", false, [&] { f.launch(); });
	EQ(f.app->rows().size(), (size_t)11505);
	printf("채널 11508개(ms): %s\n", said.c_str());
	CHECK(worst < 1500);
}

static void testSuspendAndScreenOff()
{
	// (09) 덮개를 닫았다 열면 정지 상태로 남고 A로만 다시 연결한다
	Fixture f;
	f.press({Btn::A});
	f.playing();
	size_t n = f.player.opened.size();
	f.now += 3600000;
	f.app->suspend(f.now);
	f.run(30000);
	CHECK(f.st() == PlayState::Stopped);
	EQ(f.player.opened.size(), n);
	f.press({Btn::A});
	EQ(f.player.opened.size(), n + 1);
	f.playing();
	f.tapRect(lay::foot(1));
	CHECK(f.app->panelsOff() == PanelsOff::Bottom);
	f.press({Btn::A});		// 켜기만 한다
	CHECK(f.app->panelsOff() == PanelsOff::None && f.st() == PlayState::Playing);
	f.tapRect(lay::foot(1));
	f.tapRect(lay::key(2));
	CHECK(f.app->panelsOff() == PanelsOff::None && f.st() == PlayState::Playing);
	f.tapRect(lay::foot(1));
	f.player.push(PlayerEvent::Error, f.player.last(), Err::Denied);
	f.run(100);
	CHECK(f.app->panelsOff() == PanelsOff::None);
}

static void testStream()
{
	std::string b = "https://a.invalid/live/ch1/index.m3u8?t=1";
	EQ(resolveUrl(b, "720/x.m3u8"), std::string("https://a.invalid/live/ch1/720/x.m3u8"));
	EQ(resolveUrl(b, "../y.m3u8?k=2"), std::string("https://a.invalid/live/y.m3u8?k=2"));
	EQ(resolveUrl(b, "/z"), std::string("https://a.invalid/z"));
	EQ(resolveUrl(b, "//b.invalid/z"), std::string("https://b.invalid/z"));
	EQ(resolveUrl(b, "http://c.invalid/q"), std::string("http://c.invalid/q"));
	EQ(resolveUrl("http://a.invalid", "x"), std::string("http://a.invalid/x"));
	std::string m = "#EXTM3U\n"
		"#EXT-X-STREAM-INF:BANDWIDTH=5000000,RESOLUTION=1920x1080,CODECS=\"avc1.64,mp4a.40.2\"\nhi.m3u8\n"
		"#EXT-X-STREAM-INF:BANDWIDTH=900000,RESOLUTION=854x480\nmid.m3u8\n"
		"#EXT-X-STREAM-INF:BANDWIDTH=2000000,RESOLUTION=1280x720\nhd.m3u8\n"
		"#EXT-X-STREAM-INF:BANDWIDTH=64000,CODECS=\"mp4a.40.2\"\naudio.m3u8\n";
	SubPlaylist p = readSubPlaylist(m, b, 720);
	CHECK(p.type == SubPlaylist::Goto);
	EQ(p.url, std::string("https://a.invalid/live/ch1/hd.m3u8"));
	EQ(readSubPlaylist(m, b, 480).url, std::string("https://a.invalid/live/ch1/mid.m3u8"));
	EQ(readSubPlaylist(m, b, 240).url, std::string("https://a.invalid/live/ch1/mid.m3u8"));
	CHECK(readSubPlaylist("#EXTM3U\n#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID=\"a\",URI=\"a.m3u8\"\n#EXT-X-STREAM-INF:BANDWIDTH=1,AUDIO=\"a\"\nv.m3u8\n", b, 720).type == SubPlaylist::HlsKeep);
	CHECK(readSubPlaylist("#EXTM3U\n#EXT-X-TARGETDURATION:4\n#EXTINF:4,\ns.ts\n", b, 720).type == SubPlaylist::HlsMedia);
	EQ(readSubPlaylist("[playlist]\nNumberOfEntries=1\nFile1=http://r.invalid/mp3\nTitle1=R\n", b, 720).url, std::string("http://r.invalid/mp3"));
	EQ(readSubPlaylist("#EXTM3U\r\n#EXTINF:-1,R\r\nhttp://r.invalid/aac\r\n", b, 720).url, std::string("http://r.invalid/aac"));
	CHECK(readSubPlaylist("#EXTM3U\nfile:///etc/passwd\n", b, 720).type == SubPlaylist::Empty);
	CHECK(readSubPlaylist("ID3....", b, 720).type == SubPlaylist::None);
	const std::string h = "#EXTM3U\n#EXT-X-TARGETDURATION:4\n";
	CHECK(readSubPlaylist(h + "#EXTINF:4,\nok.ts\n#EXTINF:4,\nfile:///etc/passwd\n", b, 720).type == SubPlaylist::Blocked);
	CHECK(readSubPlaylist(h + "#EXT-X-KEY:METHOD=AES-128,URI=\"file:///etc/passwd\"\n#EXTINF:4,\ns.ts\n", b, 720).type == SubPlaylist::Blocked);
	CHECK(readSubPlaylist(h + "#EXT-X-KEY:METHOD=AES-128,URI=\"k.bin\"\n#EXTINF:4,\ns.ts\n", b, 720).type == SubPlaylist::HlsMedia);
	CHECK(readSubPlaylist(h + "#EXT-X-KEY:METHOD=SAMPLE-AES,URI=\"skd://x\"\n#EXTINF:4,\ns.ts\n", b, 720).type == SubPlaylist::Locked);
	EQ(icyTitle("StreamTitle='It's 바나나 - 밤';StreamUrl='';"), std::string("It's 바나나 - 밤"));
	EQ(icyTitle("StreamTitle='\xB9\xD9';"), std::string(""));
	EQ(icyTitle("StreamTitle='';"), std::string(""));
	Timeline t;
	EQ(t.fix(100), 100.0);
	EQ(t.fix(104), 104.0);
	CHECK(t.fix(0) > 104 && t.last < 104.1);
	CHECK(t.fix(1) > 105 && t.last < 105.1);
}

static void testTheme()
{
	Fixture f(10, 3);
	auto shown = [&] { std::string s = f.app->modalItems()[App::ThemeRow]; return s.substr(s.find('\t') + 1); };
	CHECK(f.app->state().theme == ThemeId::Night);
	f.press({Btn::A});
	f.playing();
	size_t opened = f.player.opened.size();
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::Down, Btn::A});
	EQ(f.app->modalCursor(), App::ThemeRow);
	// 바꾸는 즉시 다시 그리게 하고, 재생과 창은 그대로 둔다
	auto step = [&](Btn b, int want) {
		unsigned rev = f.app->revision();
		f.press({b});
		CHECK((int)f.app->state().theme == want && f.app->revision() != rev);
		EQ(shown(), std::string(tr(themeName((ThemeId)want))));
	};
	const int last = ThemeCount - 1;
	for (int i = 1; i <= ThemeCount; i++) step(i % 2 ? Btn::Right : Btn::A, i % ThemeCount);	// 끝에서 처음으로 돈다
	step(Btn::Left, last);
	CHECK(f.app->modal() == Modal::Display && f.st() == PlayState::Playing && f.player.opened.size() == opened);
	f.run(1500);
	CHECK(read(f.storage.path("state.json")).find(std::string("\"theme\": \"") + themeKey((ThemeId)last) + "\"") != std::string::npos);
	f.launch();
	CHECK((int)f.app->state().theme == last);
	// 터치로도 바꾼다
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A});
	f.tapRect(lay::modalRow(App::DisplayRow));
	f.tapRect(lay::modalRow(App::ThemeRow));
	CHECK(f.app->state().theme == ThemeId::Night);
	for (int i = 0; i < ThemeCount; i++) for (int k = i + 1; k < ThemeCount; k++) CHECK(themeName((ThemeId)i) != themeName((ThemeId)k) && std::string(themeKey((ThemeId)i)) != themeKey((ThemeId)k));
}

static void testSystemAccent()
{
	Fixture f(10, 3);
	f.press({Btn::A});
	f.playing();
	size_t opened = f.player.opened.size();
	auto display = [&] {
		f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::Down, Btn::A, Btn::Down});
		CHECK(f.app->modal() == Modal::Display && f.app->modalCursor() == App::AccentRow);
	};
	display();
	CHECK(f.app->state().systemAccent);
	for (Btn key : {Btn::Left, Btn::Right, Btn::A})
	{
		bool before = f.app->state().systemAccent;
		unsigned rev = f.app->revision();
		f.press({key});
		CHECK(f.app->state().systemAccent != before && f.app->revision() != rev);
		EQ(f.app->modalItems()[App::AccentRow], std::string(tr(S::SetSystemAccent)) + "\t" + tr(before ? S::Off : S::On));
	}
	CHECK(f.st() == PlayState::Playing && f.player.opened.size() == opened);
	f.run(1500);
	f.launch();
	CHECK(!f.app->state().systemAccent);
	display();
	f.tapRect(lay::modalRow(App::AccentRow));
	CHECK(f.app->state().systemAccent);
	f.tapRect(lay::modalClose());
	CHECK(f.app->modal() == Modal::Settings && f.app->modalCursor() == App::DisplayRow);
	f.app->shutdown();
	f.launch();
	CHECK(f.app->state().systemAccent);
}

// 조작 한 번에 메뉴 소리가 많아야 하나 나고, 아무것도 바뀌지 않으면 나지 않는다
// 음량을 바꾸면 위 화면에 1.5초 보인다. 기기의 음량은 보여 주기만 하고 앱의 값은 건드리지 않는다
static void testFill()
{
	Fixture f;
	auto fill = [&] { return f.app->state().fill; };
	f.press({Btn::Down, Btn::Up});		// 목록에서는 커서만 움직인다
	CHECK(!fill());
	f.press({Btn::A});
	f.playing();
	size_t n = f.player.opened.size();
	f.press({Btn::Up});
	CHECK(fill() && f.st() == PlayState::Playing && f.player.opened.size() == n && !f.app->toast().empty());
	f.app->button(Btn::Up, f.now += 400, true);		// 누르고 있으면 되풀이되지 않는다
	f.app->button(Btn::Up, f.now += 90, true);
	CHECK(fill());
	int v = f.app->state().volume;
	f.app->button(Btn::Right, f.now += 90, true);	// 음량은 되풀이된다
	EQ(f.app->state().volume, v + 5);
	f.run(3000);
	CHECK(f.app->toast().empty());
	f.launch();
	CHECK(fill());		// 다시 켜도 남는다
	f.press({Btn::A});
	f.playing();
	f.tapRect(lay::fill);
	CHECK(!fill());
	f.tapRect(lay::fill);
	CHECK(fill());
	f.press({Btn::R});		// 채널을 바꿔도 그대로
	f.playing();
	CHECK(fill());
	f.tapRect(lay::foot(1));
	f.press({Btn::Up});		// 꺼진 화면을 켜기만 한다
	CHECK(fill() && f.app->panelsOff() == PanelsOff::None);
	f.press({Btn::Select, Btn::R, Btn::A});
	f.playing();
	CHECK(f.app->playback().channel().kind == Kind::Radio && !f.app->canFill());
	f.press({Btn::Up});		// 라디오에는 그림이 없다
	f.tapRect(lay::fill);
	CHECK(fill() && f.app->modal() == Modal::None);
	for (int i = 0; i < 3; i++) CHECK(lay::fill.x + lay::fill.w <= lay::foot(i).x);

	State s;
	CHECK(State::fromJson("{\"version\":1,\"settings\":{\"volume\":40}}", s) && !s.fill);	// 앞선 버전의 상태 파일
}

// The radio visuals: ↑ changes them, ↓ makes them take up the whole top screen
static void testVisuals()
{
	Fixture f;
	int next = 0;
	auto full = [&] { return f.app->state().visualFull; };
	f.press({Btn::R, Btn::A});
	f.playing();
	CHECK(f.app->playback().channel().kind == Kind::Radio);
	f.press({Btn::Down, Btn::Up});			// a handheld without visuals
	CHECK(!full() && !f.app->canSkipVisual());
	f.app->onNextVisual = [&] { next++; };
	f.press({Btn::Up});
	EQ(next, 1);
	f.press({Btn::Down});
	CHECK(full() && f.st() == PlayState::Playing);
	f.app->button(Btn::Down, f.now += 400, true);	// holding it doesn't repeat
	CHECK(full());
	f.tapRect(lay::visual(1));
	CHECK(!full());
	f.tapRect(lay::visual(0));
	EQ(next, 2);
	f.press({Btn::Down});
	f.run(3000);
	f.launch();
	CHECK(full());							// it is remembered
	CHECK(!f.app->state().fill);
	for (int i = 0; i < 2; i++) CHECK(lay::visual(i).x + lay::visual(i).w <= (i ? lay::foot(0).x : lay::visual(1).x));

	// Settings: visuals, the theme's picture, the picture without moving bars, and around again
	Fixture g;
	g.app->onNextVisual = [] {};
	g.press({Btn::R, Btn::A});
	g.playing();
	auto is = [&](bool waves, bool visuals) { return g.app->state().waves == waves && g.app->state().visuals == visuals; };
	CHECK(is(true, true) && g.app->canSkipVisual());
	g.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::Down, Btn::A, Btn::Down, Btn::Down});
	CHECK(g.app->modal() == Modal::Display && g.app->modalCursor() == App::WavesRow);
	CHECK(g.app->modalItems()[App::WavesRow] == std::string(tr(S::SetWaves)) + "\t" + tr(S::RadioVisuals));
	g.press({Btn::Right});
	CHECK(is(true, false) && !g.app->canSkipVisual());
	g.press({Btn::Right});
	CHECK(is(false, false));
	g.press({Btn::Right});
	CHECK(is(true, true));
	g.press({Btn::Left, Btn::Left});
	CHECK(is(true, false));
	g.run(3000);
	g.launch();
	CHECK(is(true, false));					// it is remembered
	g.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A});
	g.tapRect(lay::modalRow(App::DisplayRow));
	auto shown = [&](S mode) {
		return g.app->modalItems()[App::WavesRow] == std::string(tr(S::SetWaves)) + "\t" + tr(mode);
	};
	CHECK(shown(S::RadioPicture));
	g.tapRect(lay::modalRow(App::WavesRow));
	CHECK(shown(S::RadioStill) && is(false, false));
	g.tapRect(lay::modalRow(App::WavesRow));
	CHECK(shown(S::RadioPicture) && is(true, false));
	g.app->onNextVisual = [] {};
	g.tapRect(lay::modalRow(App::WavesRow));
	g.tapRect(lay::modalRow(App::WavesRow));
	CHECK(shown(S::RadioVisuals) && is(true, true));
	CHECK(g.app->state().systemAccent && g.app->state().theme == ThemeId::Night);
	State s;
	CHECK(State::fromJson("{\"version\":1,\"settings\":{\"volume\":40}}", s) && !s.visualFull && s.visuals);
}

static void testVolumeCard()
{
	Fixture f;
	f.run(500);
	auto card = [&] { return f.app->volumeCard(); };
	CHECK(card().percent == -1);
	f.press({Btn::A});
	f.playing();
	f.press({Btn::Right});
	CHECK(card().percent == 65 && !card().device);
	f.run(1000);
	CHECK(card().percent == 65);
	unsigned rev = f.app->revision();
	f.run(700);
	CHECK(card().percent == -1 && f.app->revision() != rev);
	for (int i = 0; i < 10; i++) f.press({Btn::Right});
	f.run(2000);
	f.press({Btn::Right});
	CHECK(card().percent == 100 && f.app->state().volume == 100);	// 끝에서 눌러도 보인다
	f.app->showVolume(true, 45, f.now);
	CHECK(card().percent == 45 && card().device && f.app->state().volume == 100);
	f.app->showVolume(true, 140, f.now);
	CHECK(card().percent == 100);
	f.run(1600);
	CHECK(card().percent == -1);
	f.press({Btn::Select, Btn::Right});		// 목록에서 → 는 음량이 아니다
	CHECK(card().percent == -1);
}

static void testMenuSounds()
{
	Fixture f(10, 3);
	std::vector<std::pair<Cue, int>> got;
	auto listen = [&] { f.app->onCue = [&](Cue c, int v) { got.push_back({c, v}); }; };
	auto expect = [&](const char* what, Cue want, int volume = 60) {
		bool ok = want == Cue::None ? got.empty() : got.size() == 1 && got[0].first == want && got[0].second == volume;
		checks++;
		if (!ok) { fails++; printf("실패 메뉴 소리 %s: %zu개, 첫 소리 %d\n", what, got.size(), got.empty() ? 0 : (int)got[0].first); }
		got.clear();
	};
	auto press = [&](const char* what, Btn b, Cue want, int volume = 60) { f.press({b}); expect(what, want, volume); };
	listen();
	f.run(500);
	expect("켰을 때", Cue::None);
	press("맨 위에서 ↑", Btn::Up, Cue::None);
	press("↓", Btn::Down, Cue::Move);
	press("→", Btn::Right, Cue::Move);
	press("맨 끝으로", Btn::Right, Cue::Move);
	press("맨 끝에서 →", Btn::Right, Cue::None);
	press("R", Btn::R, Cue::Tab);
	press("L", Btn::L, Cue::Tab);
	press("즐겨찾기 넣기", Btn::X, Cue::On);
	press("즐겨찾기 빼기", Btn::X, Cue::Off);
	press("재생한 것이 없는데 SELECT", Btn::Select, Cue::No);
	press("그룹", Btn::Y, Cue::Ok);
	press("그룹에서 ↓", Btn::Down, Cue::Move);
	press("그룹 고르기", Btn::A, Cue::Ok);
	press("재생", Btn::A, Cue::Ok);
	press("연결 취소", Btn::B, Cue::None);
	press("다시 보기", Btn::A, Cue::Ok);
	// 방송을 켜 둔 동안에는 무엇을 눌러도 조용하다: 연결 중, 재생 중, 다시 연결하려고 기다리는 중
	auto quiet = [&](const char* what) {
		f.press({Btn::Right, Btn::Left, Btn::X, Btn::X, Btn::Up, Btn::Select, Btn::Down, Btn::Up, Btn::R, Btn::L, Btn::X, Btn::X,
			Btn::Y, Btn::Down, Btn::B, Btn::Start, Btn::Down, Btn::B, Btn::Select});
		f.tapRect(lay::key(5));
		f.tapRect(lay::tab(1));
		f.tapRect(lay::tab(0));
		f.tapRect(lay::nowBar);
		CHECK(f.app->playback().active() && f.app->screen() == Screen::Player);
		expect(what, Cue::None);
	};
	quiet("연결 중");
	f.playing();
	expect("방송이 나오기 시작할 때", Cue::None);
	quiet("재생 중");
	f.player.push(PlayerEvent::Error, f.player.last(), Err::Network);
	f.run(100);
	CHECK(f.st() == PlayState::Waiting);
	quiet("다시 연결하기 전");
	f.run(2500);
	f.playing();
	press("다음 채널", Btn::R, Cue::None);
	f.playing();
	press("방송 중 꽉 채우기", Btn::Up, Cue::None);
	press("정지", Btn::A, Cue::None);
	press("멈춘 채 ↓", Btn::Down, Cue::None);
	press("멈춘 채 ↑", Btn::Up, Cue::Ok);
	press("음량 올리기", Btn::Right, Cue::Move);
	f.press({Btn::Right, Btn::Right, Btn::Right, Btn::Right, Btn::Right, Btn::Right, Btn::Right});
	got.clear();
	press("음량이 100일 때 →", Btn::Right, Cue::None);
	press("재생 화면에서 ↓", Btn::Down, Cue::None);
	press("목록으로", Btn::Select, Cue::Back);
	press("재생 화면으로", Btn::Select, Cue::Ok);
	press("다시 보기", Btn::A, Cue::Ok);
	f.player.push(PlayerEvent::Error, f.player.last(), Err::Denied);
	f.run(100);
	CHECK(f.st() == PlayState::Failed);
	press("실패한 뒤 목록으로", Btn::B, Cue::Back);
	press("종료 확인", Btn::B, Cue::Ok);
	press("이미 취소에 있을 때 ←", Btn::Left, Cue::None);
	press("종료로", Btn::Right, Cue::Move);
	press("닫기", Btn::B, Cue::Back);
	press("메뉴", Btn::Start, Cue::Ok);
	f.press({Btn::Down, Btn::Down, Btn::Down});
	got.clear();
	press("목록 다시 읽기", Btn::A, Cue::Ok);
	std::string good = read(f.storage.path("tv.m3u"));
	auto reload = [&](const char* what, const std::string& text, Cue want) {
		write(f.storage.path("tv.m3u"), text);
		f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down});
		got.clear();
		press(what, Btn::A, want);
		CHECK(f.app->modal() == Modal::Report);		// 문제가 있으면 결과 창이 열린다
		f.press({Btn::B});
	};
	reload("몇 줄만 잘못된 목록", good + "#EXTINF:-1,나쁜 주소\nftp://example.invalid/x\n", Cue::Ok);
	reload("읽을 수 없는 목록", "\xB9\xD9\xB3\xAA\n", Cue::No);
	write(f.storage.path("tv.m3u"), good);
	f.press({Btn::Start, Btn::Up, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::Down});
	got.clear();
	press("화면 끄기", Btn::A, Cue::Back);
	press("화면을 다시 켜는 버튼", Btn::Down, Cue::None);

	// 터치
	f.tapRow(1);
	expect("행 누르기", Cue::Ok);
	f.playing();
	f.tapRect(lay::key(2));
	expect("정지 버튼", Cue::None);
	f.tapRect(lay::key(5));
	expect("재생 화면의 목록 버튼", Cue::Back);
	f.tapAt(lay::StarX + 10, lay::ListY + 10);
	expect("별 누르기", Cue::On);
	f.tapRect(lay::tab(1));
	expect("탭 누르기", Cue::Tab);
	f.tapRect(lay::tab(1));
	expect("지금 탭 누르기", Cue::None);
	f.tapRect(lay::nowBar);
	expect("현재 방송 누르기", Cue::Ok);
	f.tapAt(lay::volume.x + lay::volume.w / 2, lay::volume.y + 10);
	expect("음량 막대", Cue::None);		// 끄는 동안 계속 울리지 않게
	f.app->suspend(f.now);
	expect("절전", Cue::None);

	// 휴대폰 페이지에서 한 일은 소리가 없고, 다음 버튼의 소리로 새어 나오지도 않는다
	Channel c;
	c.kind = Kind::Radio; c.name = "휴대폰 FM"; c.url = "https://example.invalid/fm";
	f.press({Btn::B, Btn::L, Btn::Left, Btn::Left});
	got.clear();
	EQ(f.app->addChannels({c}, f.now).added, 1);
	std::string id;
	for (auto& x : f.app->channels()) if (x.name == c.name) id = x.id;
	CHECK(f.app->deleteAdded(id, f.now));
	expect("휴대폰 페이지", Cue::None);
	press("그 뒤의 L", Btn::L, Cue::Tab);

	// 설정: ← →는 양 끝에서 멈추고 A는 끝에서 꺼짐으로 돌아간다. 바꾼 음량으로 바로 들려준다
	auto value = [&] { std::string s = f.app->modalItems()[App::SoundsRow]; return s.substr(s.find('\t') + 1); };
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::Down, Btn::Down, Btn::A});
	got.clear();
	EQ(value(), std::string("60%"));
	press("80%", Btn::Right, Cue::Ok, 80);
	press("100%", Btn::Right, Cue::Ok, 100);
	press("100%에서 →", Btn::Right, Cue::None);
	press("A로 끔", Btn::A, Cue::None);
	EQ(value(), std::string("Off"));
	press("끈 동안 ↓", Btn::Down, Cue::None);
	press("끈 동안 ↑", Btn::Up, Cue::None);
	press("끈 상태에서 ←", Btn::Left, Cue::None);
	press("20%", Btn::Right, Cue::Ok, 20);
	f.tapRect(lay::modalRow(App::SoundsRow));
	expect("터치로 40%", Cue::Ok, 40);
	EQ(f.app->state().volume, 50);		// 방송 음량과 따로다
	f.run(1500);
	f.launch();
	EQ(f.app->state().menuSounds, 40);

	State s;
	CHECK(State::fromJson("{\"version\":1,\"settings\":{\"volume\":35}}", s) && s.menuSounds == 60);	// 0.0.6까지의 파일
	CHECK(State::fromJson("{\"version\":1,\"settings\":{\"menuSounds\":-5}}", s) && s.menuSounds == 0);
	CHECK(State::fromJson("{\"version\":1,\"settings\":{\"menuSounds\":500}}", s) && s.menuSounds == 100);
}

static std::string jamo(const std::u32string& s) { std::string r; for (char32_t c : s) r += c == 0xFFFD ? "?" : utf8(c); return r; }

static void testSearchKey()
{
	auto key = [](const char* s) { return jamo(searchKey(s)); };
	EQ(key("KBS 뉴스"), std::string("KBSㄴㅅ"));
	EQ(key("  까치 · 똥빵, 쌍쯔!"), std::string("ㄱㅊㄷㅂㅅㅈ"));		// 된소리는 예사소리로, 빈칸과 기호는 뺀다
	EQ(key("ㅋㅋ TV-24"), std::string("ㅋㅋTV24"));
	EQ(key("힣가"), std::string("ㅎㄱ"));
	EQ(key("CCTV-1 综合"), std::string("CCTV1ZH"));
	EQ(key("ＣＣＴＶ５＋"), std::string("CCTV5"));
	EQ(key("湖南卫视"), std::string("HNWS"));
	EQ(key("重庆卫视"), std::string("CQWS"));
	EQ(key("重點 重慶"), std::string("ZDCQ"));
	EQ(key("香蕉调频 FM"), std::string("XJTPFM"));
	EQ(key("西藏藏语卫视"), std::string("XZZYWS"));
	EQ(key("收藏天下 调查"), std::string("SCTXDC"));
	EQ(key("音乐之声"), std::string("YYZS"));
	EQ(key("快乐 西藏"), std::string("KLXZ"));
	EQ(key("鳳凰衛視 翡翠臺"), std::string("FHWSFCT"));
	EQ(key("Télé Zürich Ångström"), std::string("TELEZURICHANGSTROM"));
	EQ(key("Việt Nam Național Fußball Cœur Ærø Łódź"), std::string("VIETNAMNATIONALFUSSBALLCOEURAEROLODZ"));
	EQ(key("Cafe\xCC\x81 ×÷"), std::string("CAFE"));		// 따로 붙인 부호, 곱하기와 나누기
	EQ(key("テレビ é東"), std::string("???ED"));		// 가나는 칠 수 없으므로 자리만 남는다
	EQ(key("📺 Первый\xFF"), std::string("???????"));
	EQ(key(""), std::string(""));
}

static void testSearch()
{
	Fixture f(0, 0);
	write(f.storage.path("tv.m3u"), "#EXTINF:-1 tvg-id=\"a\" group-title=\"뉴스\",아침 뉴스\nhttps://a.invalid/1\n#EXTINF:-1 tvg-id=\"b\" group-title=\"생활\",뉴스 바나나\nhttps://a.invalid/2\n"
		"#EXTINF:-1 tvg-id=\"c\" group-title=\"생활\",바나나 TV\nhttps://a.invalid/3\n#EXTINF:-1 tvg-id=\"d\" group-title=\"생활\",CNN\nhttps://a.invalid/4\n");
	write(f.storage.path("radio.m3u"), "#EXTINF:-1 tvg-id=\"e\" group-title=\"뉴스\",뉴스 FM\nhttps://a.invalid/5\n#EXTINF:-1 tvg-id=\"f\" group-title=\"음악\",Jazz 24\nhttps://a.invalid/6\n");
	f.launch();
	auto found = [&] { std::string s; for (int i : f.app->finder().found()) s += f.app->channels()[i].id.substr(f.app->channels()[i].id.find(':') + 1); return s; };
	auto on = [&] { return f.app->letter() < 0 ? std::string("결과") : utf8(f.app->finder().keys()[f.app->letter()]); };
	auto tapKey = [&](const char* k) {
		auto& keys = f.app->finder().keys();
		for (size_t i = 0; i < keys.size(); i++) if (utf8(keys[i]) == k) { f.tapRect(lay::findKey(f.app->modalRows(), (int)i)); return; }
		CHECK(!"자판에 없는 글자");
	};
	auto open = [&] { f.press({Btn::Start, Btn::A}); CHECK(f.app->modal() == Modal::Search); };

	// 방송을 틀어 둔 채 그룹으로 거른 목록에서 연다. 찾는 동안 방송은 그대로다
	f.press({Btn::Y, Btn::Down, Btn::A, Btn::A});
	f.playing();
	f.press({Btn::Select});
	EQ(f.app->rows().size(), (size_t)1);
	size_t opened = f.player.opened.size();
	open();
	EQ(on(), std::string("ㄱ"));
	EQ(f.app->finder().keys().size(), (size_t)50);
	CHECK(found().empty() && f.app->finder().leads(U'ㄴ') && f.app->finder().leads(U'2') && !f.app->finder().leads(U'ㄱ') && !f.app->finder().leads(U'Q'));
	f.press({Btn::Right, Btn::A});
	EQ(f.app->finder().text(), std::string("ㄴ"));
	EQ(found(), std::string("beac"));		// 그 글자로 시작하는 이름이 먼저다
	f.press({Btn::Right, Btn::Right, Btn::Right, Btn::Right, Btn::Right, Btn::A});
	EQ(f.app->finder().text(), std::string("ㄴㅅ"));
	EQ(found(), std::string("bea"));
	CHECK(f.app->finder().leads(U'ㅂ') && f.app->finder().leads(U'F') && !f.app->finder().leads(U'ㄴ'));
	CHECK(f.player.opened.size() == opened && f.st() == PlayState::Playing && f.app->tab() == Tab::TV && f.app->rows().size() == 1);

	// 결과로 갔다가 돌아오기: START, 또는 맨 윗줄의 ↑와 끝 행의 ↓
	f.press({Btn::Start});
	CHECK(on() == "결과" && f.app->modalCursor() == 0);
	f.press({Btn::Start, Btn::Up, Btn::Up});
	EQ(on(), std::string("결과"));
	f.press({Btn::Up, Btn::Down, Btn::Down});
	CHECK(on() == "결과" && f.app->modalCursor() == 2);
	f.press({Btn::Down});
	EQ(on(), std::string("7"));
	f.press({Btn::Start, Btn::Up, Btn::A});		// 라디오 채널: 그 탭으로 옮겨 재생한다
	CHECK(f.app->modal() == Modal::None && f.app->screen() == Screen::Player && f.app->tab() == Tab::Radio);
	EQ(f.player.opened.back().second, std::string("radio:e"));
	EQ(f.cursorId(), std::string("radio:e"));
	EQ(f.app->orderCount(), 2);
	f.playing();

	// 걸러서 보이지 않던 채널을 고르면 그룹을 푼다
	open();
	CHECK(f.app->finder().empty() && found().empty());		// 전에 친 글자는 남지 않는다
	for (const char* k : {"ㅂ", "ㄴ", "ㄴ", "T"}) tapKey(k);
	EQ(found(), std::string("c"));
	EQ(f.app->modalRows(), 3);
	f.tapRect(lay::findRow(1));		// 빈 행
	CHECK(f.app->modal() == Modal::Search);
	f.tapRect(lay::findRow(0));
	EQ(f.player.opened.back().second, std::string("tv:c"));
	CHECK(f.app->group().empty() && f.app->rows().size() == 4 && f.cursorId() == "tv:c");
	f.playing();
	opened = f.player.opened.size();
	open();
	for (const char* k : {"N", "T", "V"}) tapKey(k);		// 맞는 것이 없으면 결과로 가지 않는다
	CHECK(found().empty());
	f.press({Btn::Start});
	EQ(on(), std::string("V"));
	f.tapRect(lay::findErase);
	f.press({Btn::X});
	EQ(found(), std::string("d"));
	f.press({Btn::X, Btn::X, Btn::X});
	CHECK(f.app->finder().empty() && f.app->modal() == Modal::Search);
	for (int i = 0; i < 30; i++) tapKey("ㄴ");
	EQ(f.app->finder().text().size(), Search::Max * 3);
	for (char32_t c : f.app->finder().keys()) CHECK(!f.app->finder().leads(c));
	f.press({Btn::B});
	CHECK(f.app->modal() == Modal::None && f.app->screen() == Screen::Player && f.st() == PlayState::Playing && f.player.opened.size() == opened);
	// 나오고 있는 방송을 고르면 다시 연결하지 않는다
	open();
	for (const char* k : {"ㅂ", "ㄴ", "ㄴ", "T"}) tapKey(k);
	f.press({Btn::Start, Btn::A});
	CHECK(f.player.opened.size() == opened && f.app->screen() == Screen::Player && f.app->modal() == Modal::None);

	// 자판의 커서: 줄 안에서 돌고, 짧은 마지막 줄에서는 끝 글자로
	Fixture g(0, 40);
	std::string t = read(g.storage.path("radio.m3u")), plain;
	for (size_t i = 0; i < t.size();) { size_t b = i; uint32_t c = nextCodepoint(t, i); if (c < 0x80) plain += t.substr(b, i - b); }
	write(g.storage.path("radio.m3u"), plain);
	g.launch();
	g.press({Btn::Start, Btn::A});
	EQ(g.app->finder().keys().size(), (size_t)36);		// 한글 이름이 없으면 첫소리도 없다
	EQ(g.app->modalRows(), 4);
	EQ(g.app->letter(), 10);
	g.press({Btn::Left});
	EQ(g.app->letter(), 19);
	g.press({Btn::Down, Btn::Down});
	EQ(g.app->letter(), 35);
	g.press({Btn::Down});
	EQ(g.app->letter(), 35);
	g.press({Btn::Right});
	EQ(g.app->letter(), 30);
	g.press({Btn::Up, Btn::Up, Btn::Up, Btn::Up});
	EQ(g.app->letter(), 0);			// 결과가 없으면 맨 윗줄에 머문다
	// 결과가 많을 때: 넘기기와 밀기
	g.press({Btn::Down, Btn::Down, Btn::Right, Btn::Right, Btn::Right, Btn::Right, Btn::Right, Btn::Right, Btn::Right, Btn::A});
	EQ(g.app->finder().text(), std::string("R"));
	EQ(g.app->modalCount(), 40);
	g.press({Btn::Start, Btn::Right, Btn::Right, Btn::Down});
	CHECK(g.app->modalCursor() == 9 && g.app->modalTop() == 6);
	Rect r = lay::findRow(2);
	g.app->touch(Touch::Down, 200, r.y + 10, g.now += 50);
	for (int y = 0; y >= -96; y -= 16) g.app->touch(Touch::Move, 200, r.y + 10 + y, g.now += 16);
	g.app->touch(Touch::Up, 200, r.y - 86, g.now += 16);
	CHECK(g.app->modalTop() == 8 && g.app->modal() == Modal::Search && g.player.opened.empty());
	g.tapRect(r);
	EQ(g.player.opened.back().second, std::string("radio:r11"));
	// 자판을 문질러도 결과가 밀리거나 글자가 들어가지 않는다
	g.press({Btn::Start, Btn::A});
	Rect k = lay::findKey(4, 12);
	g.slipAt(k, 60);
	CHECK(g.app->finder().empty());
	g.tapRect(lay::findKey(4, 27));
	EQ(g.app->finder().text(), std::string("R"));
	for (int i : {12, 27, 35}) g.slipAt(lay::findKey(4, i), -60);
	CHECK(g.app->finder().text() == "R" && g.app->modalTop() == 0 && g.app->modalCount() == 40);
	g.slipAt(lay::findErase, 60);
	EQ(g.app->finder().text(), std::string("R"));
	g.slipAt(k, 8);
	EQ(g.app->finder().text(), std::string("RC"));

	// 채널이 없으면 열지 않는다
	Fixture e(0, 0);
	e.press({Btn::Start, Btn::A});
	CHECK(e.app->modal() == Modal::None && !e.app->toast().empty());

	// 자판과 결과의 누르는 곳: 화면 안에 있고 서로 겹치지 않고 40x36보다 작지 않다
	for (int rows : {3, 4})
	{
		std::vector<Rect> a{lay::findErase, lay::modalClose()};
		for (int i = 0; i < rows; i++) a.push_back(lay::findRow(i));
		for (int i = 0; i < (rows == 3 ? 50 : 36); i++) a.push_back(lay::findKey(rows, i));
		for (size_t i = 0; i < a.size(); i++)
		{
			CHECK(a[i].w >= 40 && a[i].h >= 36 && a[i].x >= 0 && a[i].y >= 0 && a[i].x + a[i].w <= lay::W && a[i].y + a[i].h <= lay::hints.y);
			for (size_t j = i + 1; j < a.size(); j++) CHECK(a[i].x + a[i].w <= a[j].x || a[j].x + a[j].w <= a[i].x || a[i].y + a[i].h <= a[j].y || a[j].y + a[j].h <= a[i].y);
		}
	}
}

static void testSleep()
{
	constexpr int64_t Minute = 60000;
	Fixture f(10, 3);
	auto value = [&] { std::string s = f.app->modalItems()[App::SleepRow]; return s.substr(s.find('\t') + 1); };
	auto open = [&] { f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::Down, Btn::Down, Btn::A, Btn::Down}); EQ(f.app->modalCursor(), App::SleepRow); };
	f.press({Btn::A});
	f.playing();
	open();
	EQ(value(), std::string("Off"));
	f.press({Btn::Left});
	EQ(value(), std::string("Off"));
	for (const char* v : {"15 min", "30 min", "60 min", "90 min", "120 min", "120 min"}) { f.press({Btn::Right}); EQ(value(), std::string(v)); }
	f.press({Btn::A});		// A는 끝에서 꺼짐으로
	CHECK(value() == "Off" && f.app->sleepLeft() == 0);
	f.press({Btn::A, Btn::A, Btn::Left});
	EQ(value(), std::string("15 min"));
	EQ(f.app->sleepLeft(), 15);
	int64_t from = f.now;
	f.press({Btn::B, Btn::B});

	// 남은 분은 분마다 준다. 시간이 되기 1분 전에 알리고, 되면 멈추고 두 화면을 끈다
	auto at = [&](int64_t t) { f.player.push(PlayerEvent::Progress, f.player.last()); f.now = from + t; f.app->tick(f.now); };
	unsigned rev = f.app->revision();
	at(Minute - 1);
	CHECK(f.app->sleepLeft() == 15);
	at(Minute);
	CHECK(f.app->sleepLeft() == 14 && f.app->revision() != rev && f.app->toast().empty());
	at(14 * Minute);
	CHECK(f.app->sleepLeft() == 1 && f.app->toast() == tr(S::SleepSoon) && f.st() == PlayState::Playing);
	at(15 * Minute - 1);
	CHECK(f.st() == PlayState::Playing && f.app->panelsOff() == PanelsOff::None);
	at(15 * Minute);
	CHECK(f.st() == PlayState::Stopped && f.app->panelsOff() == PanelsOff::Both && f.app->sleepLeft() == 0);
	size_t opened = f.player.opened.size();
	f.run(5000);
	CHECK(f.app->panelsOff() == PanelsOff::Both && f.player.opened.size() == opened);
	// 첫 버튼은 화면만 켜고, 왜 꺼졌는지 알린다
	f.press({Btn::A});
	CHECK(f.app->panelsOff() == PanelsOff::None && f.st() == PlayState::Stopped && f.app->toast() == tr(S::SleepDone));
	f.run(6000);
	CHECK(f.app->toast().empty());
	f.press({Btn::A});
	CHECK(f.player.opened.size() == opened + 1);

	// 화면을 꺼 둔 채로도 돌고, 채널을 바꿔도 그대로다. 손가락으로 켜도 같다
	f.playing();
	open();
	f.press({Btn::Right});
	from = f.now;
	f.press({Btn::B, Btn::B});
	f.press({Btn::R});
	f.playing();
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A});
	EQ((int)f.app->panelsOff(), (int)PanelsOff::Bottom);
	at(14 * Minute - 1);
	CHECK(!f.app->sleepSoon());
	at(14 * Minute);
	CHECK(f.app->sleepSoon() && f.app->panelsOff() == PanelsOff::Bottom);	// 아래 화면은 그대로 두고 위 화면에 알린다
	at(14 * Minute + 6000);
	CHECK(!f.app->sleepSoon());
	at(15 * Minute);
	CHECK(f.st() == PlayState::Stopped && f.app->panelsOff() == PanelsOff::Both);
	f.tapAt(320, 200);
	CHECK(f.app->panelsOff() == PanelsOff::None && f.app->toast() == tr(S::SleepDone) && f.st() == PlayState::Stopped);
	f.run(6000);

	// 다시 연결하려고 기다리는 중이면 그 기다림도 그만둔다
	f.press({Btn::A});
	open();
	f.press({Btn::Right});
	from = f.now;
	f.press({Btn::B, Btn::B});
	at(15 * Minute - 1000);
	f.player.push(PlayerEvent::Error, f.player.last(), Err::Network);
	f.run(100);
	CHECK(f.st() == PlayState::Waiting);
	opened = f.player.opened.size();
	f.run(20000);
	CHECK(f.st() == PlayState::Stopped && f.player.opened.size() == opened && f.app->panelsOff() == PanelsOff::Both);

	// 덮개를 닫거나 앱을 다시 켜면 없던 일이 된다
	f.press({Btn::B});
	f.run(6000);
	open();
	f.press({Btn::Right, Btn::B, Btn::B});
	f.app->suspend(f.now);
	CHECK(f.app->sleepLeft() == 0 && f.app->toast() != tr(S::SleepDone));
	open();
	f.press({Btn::Right, Btn::B, Btn::B});
	f.app->shutdown();
	CHECK(read(f.storage.path("state.json")).find("leep") == std::string::npos);
	f.launch();
	EQ(f.app->sleepLeft(), 0);
	// 아무것도 재생하지 않아도 화면은 끈다. 휴대폰의 접속을 받던 화면은 닫는다
	open();
	f.press({Btn::Right});
	from = f.now;
	f.press({Btn::B, Btn::B});
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::A, Btn::A});
	CHECK(f.app->modal() == Modal::Phone);
	at(15 * Minute);
	CHECK(f.app->panelsOff() == PanelsOff::Both && f.app->modal() == Modal::None);
}

// ---- AirPlay: finding speakers and choosing where the sound goes

static std::string dnsName(std::initializer_list<const char*> labels) { std::string s; for (std::string l : labels) s += (char)l.size() + l; return s + '\0'; }
static std::string be16(int v) { return {(char)(v >> 8), (char)v}; }
static std::string record(const std::string& name, int type, const std::string& data, int ttl = 120) { return name + be16(type) + be16(1) + be16(0) + be16(ttl) + be16((int)data.size()) + data; }
static std::string answer(int n, const std::string& records) { return std::string("\0\0\x84\0\0\0", 6) + be16(n) + std::string(4, '\0') + records; }

static void testMdns()
{
	MdnsList l;
	auto take = [&](const std::string& p, int64_t now = 0) { l.take((const uint8_t*)p.data(), p.size(), now); };
	const std::string service = dnsName({"_airplay", "_tcp", "local"}), full = dnsName({"Mr. Room", "_airplay", "_tcp", "local"}), host = dnsName({"box", "local"});
	auto txt = [](std::initializer_list<const char*> v) { std::string s; for (std::string x : v) s += (char)x.size() + x; return s; };
	EQ(l.questions(0).size(), (size_t)1);
	EQ(l.questions(0)[0], std::string("\0\0\0\0\0\1\0\0\0\0\0\0", 12) + service + be16(12) + be16(1));

	// The answer may come in pieces, and a name may contain a dot. What is missing is asked for
	take(answer(1, record(service, 12, full)));
	EQ(l.found().size(), (size_t)0);
	EQ(l.questions(0).size(), (size_t)2);
	std::string srv = record(full, 33, be16(0) + be16(0) + be16(7001) + host), info = record(full, 16, txt({"deviceid=AA:BB", "flags=0x4", "model=WiiM Mini", "manufacturer=Linkplay Technology Inc."}));
	take(answer(2, srv + info));
	EQ(l.found().size(), (size_t)0);
	EQ(l.questions(0)[1], std::string("\0\0\0\0\0\1\0\0\0\0\0\0", 12) + host + be16(1) + be16(1));
	take(answer(1, record(host, 1, std::string("\xC0\0\2\x0A", 4))));
	EQ(l.found().size(), (size_t)1);
	Receiver r = l.found()[0];
	EQ(r.name, std::string("Mr. Room"));
	EQ(r.id, std::string("AA:BB"));
	EQ(r.host, std::string("192.0.2.10"));
	EQ(r.port, 7001);
	EQ(r.txt, std::string("deviceid=AA:BB flags=0x4 model=WiiM Mini manufacturer=Linkplay Technology Inc."));
	EQ(r.field("model"), std::string("WiiM Mini"));
	EQ(r.field("manufacturer"), std::string("Linkplay Technology Inc."));
	EQ(r.field("id"), std::string(""));
	EQ(r.model(), std::string("Linkplay WiiM Mini"));
	CHECK(!r.asksCode());
	for (const char* t : {"flags=0x18644 model=AppleTV14,1", "flags=0x8", "flags=0x4 pw=true"}) { Receiver x; x.txt = t; CHECK(x.asksCode()); }
	Receiver tv;
	tv.txt = "model=AppleTV14,1";
	EQ(tv.model(), std::string("Apple TV"));

	// A question, other services, and broken packets of every length change nothing. Loops in names end
	std::string all = answer(3, srv + info + record(host, 1, "\1\2\3\4"));
	MdnsList other;
	for (size_t n = 0; n < all.size(); n++) other.take((const uint8_t*)all.data(), n, 0);
	EQ(other.found().size(), (size_t)0);
	std::string question = all;
	question[2] = 0;
	MdnsList quiet;
	quiet.take((const uint8_t*)question.data(), question.size(), 0);
	EQ(quiet.questions(0).size(), (size_t)1);
	take(answer(1, std::string("\xC0\x0C", 2) + be16(12)));
	take(answer(1, record(dnsName({"_raop", "_tcp", "local"}), 12, dnsName({"X", "_raop", "_tcp", "local"}))));
	EQ(l.found().size(), (size_t)1);
	unsigned seed = 7;
	for (int i = 0; i < 20000; i++)
	{
		std::string p = all;
		for (int k = 0; k < 4; k++) { seed = seed * 1103515245 + 12345; p[2 + (seed >> 8) % (p.size() - 2)] = (char)(seed >> 20); }
		MdnsList x;
		x.take((const uint8_t*)p.data(), p.size(), 0);
		x.found();
		x.questions(0);
	}

	// It says goodbye, or stops answering
	take(answer(1, record(service, 12, full, 0)));
	EQ(l.found().size(), (size_t)0);
	take(all, 1000);
	EQ(l.found().size(), (size_t)0);		// the name with its capitals comes with the PTR record
	take(answer(1, record(service, 12, full)), 1000);
	EQ(l.found().size(), (size_t)1);
	l.expire(20000);
	EQ(l.found().size(), (size_t)1);
	l.expire(22000);
	EQ(l.found().size(), (size_t)0);
	for (const char* bad : {"", "-x", "1.2.3", "1.2.3.4.5", "256.1.1.1", "0.1.1.1", "a.b.c.d", "1.2.3.4 "}) CHECK(!validHost(bad));
}

struct FakeOutputs : IOutputs
{
	std::vector<Receiver> list;
	bool can = true, looking = false, fresh = false, cast = false, moved = false;
	int looks = 0, chosen = 0;
	std::string host;
	CastErr bad = CastErr::None;
	bool usable() const override { return can; }
	void look(bool on) override { looking = on; looks += on; }
	bool poll(std::vector<Receiver>& r) override { if (!fresh || !looking) return false; fresh = false; r = list; return true; }
	void choose(const Receiver* r, bool now) override { chosen++; moved = now; host = r ? r->host : ""; if (now) cast = r; }
	bool casting() const override { return cast; }
	CastErr trouble() override { CastErr e = bad; bad = CastErr::None; return e; }
	void answer(std::initializer_list<const char*> names)
	{
		list.clear();
		for (const char* n : names) { Receiver r; r.id = std::string("id-") + n; r.name = n; r.host = "10.0.0." + std::to_string(n[0]); r.txt = "flags=0x4"; list.push_back(r); }
		fresh = true;
	}
};

struct FakeBluetooth : IBluetooth
{
	BtState s;
	std::deque<BtEvent> events;
	bool fresh = false, looking = false;
	int searches = 0, ons = 0, leaves = 0, stops = 0;
	std::string used;
	bool usable() const override { return true; }
	void look(bool on) override { looking = on; }
	void search() override { searches++; }
	void stop() override { stops++; }
	void setVolume(int v) override { s.volume = v; }
	void turnOn() override { ons++; s.starting = true; }
	void use(const BtDevice& d) override { used = d.mac; s.busy = d.mac; }
	void leave() override { leaves++; }
	bool poll(BtState& o) override { if (!fresh) return false; fresh = false; o = s; return true; }
	bool done(BtEvent& e) override { if (events.empty()) return false; e = events.front(); events.pop_front(); return true; }
	void devices(const std::string& lines) { s.devices = parseBtDevices(lines); fresh = true; }
};

static void testBluetooth()
{
	const std::string a = "AA:BB:CC:DD:EE:01", b = "AA:BB:CC:DD:EE:02";
	auto v = parseBtDevices("junk\n" + b + "\t0\t0\tother\tZed\n" + a + "\t1\t0\taudio\tXM4\r\nAA:BB:CC:DD:EE:03\t1\t1\tgamepad\tPad\n" + b + "\t0\t0\tother\tTwice\nAA:BB:CC:DD:EE:0;\t0\t0\tother\tBad\n");
	EQ(v.size(), (size_t)2);
	CHECK(v[0].mac == a && v[0].name == "XM4" && v[0].paired && v[1].name == "Zed" && !v[1].paired);
	// A speaker's low energy side: linked, but it can't play. Only a paired one counts as connected
	const std::string objects = "   object path \"/org/bluez/hci0/dev_1\"\n dict entry(\n string \"Address\"\n variant   string \"" + a + "\"\n )\n dict entry(\n string \"AddressType\"\n variant   string \"random\"\n )\n"
		" dict entry(\n string \"Address\"\n variant   string \"" + b + "\"\n )\n dict entry(\n string \"AddressType\"\n variant   string \"public\"\n )\n string \"Name\"\n variant  string \"random\"\n";
	auto silent = silentAddresses(objects);
	CHECK(silent.size() == 1 && silent.count(a) && silentAddresses("").empty());
	v = parseBtDevices(a + "\t0\t1\tother\tOB-4 LE\n" + b + "\t0\t1\tother\tOB-4\n", silent);
	CHECK(v.size() == 1 && v[0].name == "OB-4" && !v[0].connected);
	EQ(parseBtDevices(a + "\t1\t1\taudio\tXM4\n", silent).size(), (size_t)1);

	const std::string sound = "object path \"/org/bluez/hci0/dev_AA_BB_CC_DD_EE_01\"\n string \"Volume\"\n variant uint16 9\n object path \"/org/bluez/hci0/dev_AA_BB_CC_DD_EE_01/sep1/fd0\"\n string \"Device\"\n variant object path \"/x\"\n string \"Volume\"\n variant    uint16 31\n";
	CHECK(ownVolume(sound, a) == 31 && ownVolume(sound, b) == -1 && ownVolume("", a) == -1);

	const std::string conf = "# bluetooth: on or off\naccent = blue\n bluetooth = off\nbt_audio = latency\nbluetooth=off\n";
	EQ(settingOf(conf, "bluetooth"), std::string("off"));
	EQ(withSetting(conf, "bluetooth", "on"), std::string("# bluetooth: on or off\naccent = blue\nbluetooth = on\nbt_audio = latency\n"));
	EQ(withSetting("", "bluetooth", "on"), std::string("bluetooth = on\n"));

	Fixture f;
	FakeOutputs out;
	FakeBluetooth bt;
	auto launch = [&](IOutputs* o) { f.app.reset(new App(f.player, f.storage, &f.net, &f.upd, o, &bt)); f.app->lookAtStart = false; f.app->start(f.now); };
	launch(&out);
	f.press({Btn::A});			// TV has the button too
	f.playing();
	CHECK(f.app->playback().channel().kind == Kind::TV && f.app->showsOutput());
	size_t opened = f.player.opened.size();
	f.tapRect(lay::output);
	EQ(f.app->modalCount(), 3);

	// It is off: asked first, and "Cancel" changes nothing
	f.press({Btn::Down, Btn::Down, Btn::A});
	CHECK(f.app->modal() == Modal::BlueOn && f.app->modalCursor() == 0 && !bt.ons);
	f.press({Btn::A});
	CHECK(f.app->modal() == Modal::Output && f.app->modalCursor() == 2 && !bt.ons);
	f.press({Btn::A, Btn::Right, Btn::A});
	f.run(100);
	CHECK(f.app->modal() == Modal::Blue && bt.ons == 1 && bt.looking);
	f.press({Btn::A});
	CHECK(!bt.searches);		// still turning on
	bt.s.starting = false;
	bt.fresh = true;
	bt.events.push_back({BtErr::Off, ""});
	f.run(50);
	CHECK(f.app->modal() == Modal::Output);
	EQ(f.app->toast(), std::string(tr(S::BlueCantOn)));

	// On: the list, whose cursor waits at the top until the user moves
	bt.s.on = true;
	bt.fresh = true;
	f.run(50);
	f.press({Btn::A});
	f.run(50);
	CHECK(f.app->modal() == Modal::Blue && f.app->modalCount() == 1);
	f.press({Btn::A});
	EQ(bt.searches, 1);
	bt.devices(b + "\t0\t0\tother\tZed\n");
	f.run(50);
	EQ(f.app->modalCursor(), 1);		// on the search row, where the user pressed A
	f.press({Btn::Up});
	bt.devices(b + "\t0\t0\tother\tZed\n" + a + "\t1\t0\taudio\tXM4\n");
	f.run(50);
	EQ(f.app->modalCursor(), 1);		// still Zed
	f.press({Btn::A, Btn::Up, Btn::A});
	EQ(bt.used, b);						// one at a time
	bt.s.busy.clear();
	bt.fresh = true;
	bt.events.push_back({BtErr::Pair, "Zed"});
	f.run(50);
	CHECK(f.app->modal() == Modal::Blue);
	EQ(f.app->toast(), tr(S::BlueCantPair, "Zed"));
	f.press({Btn::A});
	EQ(bt.used, a);
	bt.s.busy.clear();
	bt.s.audio = a;
	bt.s.audioName = "XM4";
	bt.devices(a + "\t1\t1\taudio\tXM4\n");
	bt.events.push_back({BtErr::None, "XM4"});
	f.run(50);
	f.run(50);
	CHECK(f.app->modal() == Modal::None && f.st() == PlayState::Playing && f.player.opened.size() == opened && !bt.looking);
	EQ(f.app->outputName(), std::string("XM4"));
	CHECK(f.app->outNow() == App::Out::Blue);

	// Lost by itself: said. Sent back by the user: only that
	bt.s.audio = bt.s.audioName = "";
	bt.fresh = true;
	f.run(50);
	EQ(f.app->toast(), tr(S::BlueLost, "XM4"));
	EQ(f.app->outputName(), std::string(tr(S::OutDevice)));
	bt.s.audio = a;
	bt.s.audioName = "XM4";
	bt.fresh = true;
	f.run(50);
	f.tapRect(lay::output);
	EQ(f.app->modalCursor(), 2);
	f.press({Btn::Up, Btn::Up, Btn::A});
	CHECK(bt.leaves == 1 && f.app->modal() == Modal::None);
	bt.s.audio = bt.s.audioName = "";
	bt.fresh = true;
	f.run(50);
	EQ(f.app->toast(), std::string(tr(S::OutHere)));

	// From AirPlay to Bluetooth: the speaker is left only once the headphones play
	f.press({Btn::Select, Btn::R, Btn::A});
	f.playing();
	f.tapRect(lay::output);
	f.press({Btn::Down, Btn::A});
	f.run(50);
	out.answer({"Office"});
	f.run(50);
	f.press({Btn::A});
	CHECK(f.app->state().cast && out.cast);
	f.tapRect(lay::output);
	f.press({Btn::Down, Btn::A});
	f.run(50);
	f.press({Btn::Down, Btn::Up, Btn::A});
	EQ(bt.used, a);
	CHECK(f.app->state().cast);
	bt.s.busy.clear();
	bt.s.audio = a;
	bt.s.audioName = "XM4";
	bt.fresh = true;
	bt.events.push_back({BtErr::None, "XM4"});
	f.run(50);
	CHECK(!f.app->state().cast && !out.cast && out.moved);
	EQ(f.app->outputName(), std::string("XM4"));

	// The device has a volume of its own; this one's stays as it was
	int mine = f.app->state().volume;
	bt.s.volume = 24;
	bt.fresh = true;
	f.run(50);
	CHECK(f.app->onBlue() && f.app->volume() == 24 && f.player.volume == mine);
	f.press({Btn::Right});
	CHECK(bt.s.volume == 29 && f.app->volume() == 29 && f.app->state().volume == mine && f.player.volume == mine);
	f.app->showVolume(true, 50, f.now);		// the handheld's buttons
	EQ(f.app->volume(), 50);

	// Its buttons: pause stops, play brings it back, whichever of the two it sends
	f.playing();
	f.app->media(MediaKey::Pause, f.now);
	CHECK(f.st() == PlayState::Stopped);
	f.app->media(MediaKey::Pause, f.now);
	CHECK(f.st() != PlayState::Stopped);
	f.playing();
	f.app->media(MediaKey::Play, f.now);
	CHECK(f.st() == PlayState::Stopped);
	f.app->media(MediaKey::Play, f.now);
	f.playing();
	f.press({Btn::A});
	CHECK(f.st() == PlayState::Stopped);
	f.app->media(MediaKey::Play, f.now);
	f.playing();
	const std::string was = f.app->playback().channel().id;
	f.app->media(MediaKey::Next, f.now);
	CHECK(f.app->playback().channel().id != was || !f.app->canStep());
	f.app->media(MediaKey::Previous, f.now);
	EQ(f.app->playback().channel().id, was);
	f.playing();
	const std::string other = bt.s.audio;
	bt.s.audio.clear();
	bt.fresh = true;
	f.run(50);
	EQ(f.app->volume(), mine);
	bt.s.audio = other;
	bt.fresh = true;
	f.run(50);

	// Another one while this one plays: asked first, and "Cancel" and B go back to the list without a word to it
	bt.used.clear();
	bt.devices(a + "\t1\t1\taudio\tXM4\n" + b + "\t0\t0\tother\tZed\n");
	f.tapRect(lay::output);
	f.press({Btn::A});
	f.run(50);
	f.press({Btn::Down, Btn::A});
	CHECK(f.app->modal() == Modal::BlueSwap && f.app->modalCursor() == 0 && f.app->picking().name == "Zed" && bt.looking);
	f.press({Btn::A});
	CHECK(f.app->modal() == Modal::Blue && f.app->modalCursor() == 1 && bt.used.empty());
	f.press({Btn::A, Btn::B});
	CHECK(f.app->modal() == Modal::Blue && f.app->modalCursor() == 1 && bt.used.empty());
	f.press({Btn::A, Btn::Right, Btn::A});
	CHECK(f.app->modal() == Modal::Blue && bt.used == b && f.app->bluetooth().busy == b);
	f.press({Btn::Up, Btn::A});
	CHECK(!bt.stops);				// another row does nothing meanwhile
	f.press({Btn::Down, Btn::A, Btn::A});
	CHECK(bt.stops == 1 && f.app->bluetooth().stopping);	// its own row gives up, once
	bt.events.push_back({BtErr::Stopped, ""});
	bt.s.busy.clear();
	bt.fresh = true;
	f.run(50);
	EQ(f.app->toast(), std::string(tr(S::Cancelled)));
	bt.used.clear();
	f.press({Btn::Up, Btn::A});
	CHECK(f.app->modal() == Modal::Blue && bt.used == a);		// the one that plays: nothing to ask
	bt.s.busy.clear();
	bt.fresh = true;

	// Bluetooth works without the AirPlay sender.
	launch(nullptr);
	f.press({Btn::Start});
	EQ(f.app->modalCount(), lay::ModalRows);
	f.press({Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::Down, Btn::Down, Btn::A});
	CHECK(f.app->modal() == Modal::Sound && f.app->modalCount() == 3);
	f.press({Btn::Down, Btn::Down, Btn::A});
	CHECK(f.app->modal() == Modal::Output && f.app->modalCount() == 2);
	f.tapRect(lay::modalClose());
	CHECK(f.app->modal() == Modal::Sound && f.app->modalCursor() == App::OutputRow);
	f.press({Btn::Left, Btn::Right});
	CHECK(f.app->modal() == Modal::Sound && f.app->modalCursor() == App::OutputRow);
	f.tapRect(lay::modalRow(App::OutputRow));
	CHECK(f.app->modal() == Modal::Output);
	f.press({Btn::B, Btn::B});
	CHECK(f.app->modal() == Modal::Settings && f.app->modalCursor() == App::SoundRow);
}

static void testOutput()
{
	Fixture f;
	FakeOutputs out;
	auto launch = [&] { f.app.reset(new App(f.player, f.storage, &f.net, &f.upd, &out)); f.app->lookAtStart = false; f.app->start(f.now); };
	launch();
	CHECK(f.app->canCast() && !f.app->showsOutput());
	f.press({Btn::R, Btn::A});
	f.playing();
	CHECK(f.app->screen() == Screen::Player && f.app->showsOutput());
	EQ(f.app->outputName(), std::string(tr(S::OutDevice)));
	size_t opened = f.player.opened.size();

	// The button on the screen, the two choices, then the list. It looks only while the list is open
	f.tapRect(lay::output);
	CHECK(f.app->modal() == Modal::Output && f.app->modalCursor() == 0 && !out.looking);
	EQ(f.app->modalCount(), 2);
	f.press({Btn::Down, Btn::A});
	f.run(100);
	CHECK(f.app->modal() == Modal::Receivers && out.looking && !f.app->foundNone());
	f.press({Btn::A, Btn::Down, Btn::Up, Btn::Left, Btn::Right});		// nothing to choose yet
	CHECK(f.app->modal() == Modal::Receivers && f.app->modalCursor() == 0 && out.chosen == 0);
	f.run(6000);
	CHECK(f.app->foundNone());
	out.answer({"Office"});
	f.run(100);
	out.answer({"Kitchen", "Office"});		// Office answered first, but the cursor waits at the top
	f.run(100);
	EQ(f.app->modalCursor(), 0);
	EQ(f.app->modalCount(), 2);
	CHECK(!f.app->foundNone());
	f.press({Btn::Down});
	// Another speaker appears above while a finger is down: the cursor stays on Office and the touch doesn't choose Bath
	Rect row = lay::modalRow(1);
	f.app->touch(Touch::Down, row.x + 40, row.y + 20, f.now += 50);
	out.answer({"Bath", "Kitchen", "Office"});
	f.run(100);
	f.app->touch(Touch::Up, row.x + 40, row.y + 20, f.now += 50);
	EQ(f.app->modalCursor(), 2);
	EQ(out.chosen, 0);
	f.press({Btn::A});
	f.run(100);
	CHECK(f.app->modal() == Modal::None && f.app->screen() == Screen::Player && !out.looking);
	CHECK(out.cast && out.moved && out.host == "10.0.0.79");
	EQ(f.app->outputName(), std::string("Office"));
	CHECK(f.st() == PlayState::Playing && f.player.opened.size() == opened);		// the station itself goes on
	CHECK(!f.app->toast().empty());

	// Kept for the next start, which looks for the speaker once more because its address may have changed
	f.run(1500);
	out = FakeOutputs();
	launch();
	CHECK(f.app->state().cast && out.host == "10.0.0.79" && !out.moved);
	f.run(100);
	CHECK(out.looking);
	out.answer({"Office"});
	out.list[0].host = "10.0.0.200";
	f.run(100);
	CHECK(!out.looking && out.host == "10.0.0.200" && !out.moved);
	EQ(f.app->state().speaker.host, std::string("10.0.0.200"));

	// The speaker is lost: say so, and show where the sound is now. The choice stays for the next station
	f.press({Btn::A});
	out.cast = true;
	f.playing();
	EQ(f.app->outputName(), std::string("Office"));
	f.progress(6000);
	out.cast = false;
	out.bad = CastErr::Lost;
	f.run(50);
	EQ(f.app->toast(), tr(S::OutLost, "Office"));
	EQ(f.app->outputName(), std::string(tr(S::OutDevice)));
	CHECK(f.app->state().cast && out.looking);
	out.bad = CastErr::Code;
	f.run(50);
	EQ(f.app->toast(), tr(S::OutCodeLost, "Office"));
	f.run(16000);
	CHECK(!out.looking);

	// From the menu, and back to this device. B goes back one step at a time
	f.press({Btn::Start});
	EQ(f.app->modalCount(), lay::ModalRows);
	EQ(f.app->modalRows(), lay::ModalRows);		// still seen at once
	f.tapRect(lay::modalRow(6));
	CHECK(f.app->modal() == Modal::Exit);
	f.press({Btn::B, Btn::Start});
	f.press({Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A, Btn::Down, Btn::Down, Btn::A});
	CHECK(f.app->modal() == Modal::Sound && f.app->modalCount() == 3);
	f.press({Btn::Down, Btn::Down, Btn::A});
	CHECK(f.app->modal() == Modal::Output && f.app->modalCursor() == 1);
	f.press({Btn::A});
	out.answer({"Attic"});
	f.run(100);
	out.answer({"Attic", "Office"});
	f.run(100);
	EQ(f.app->modalCursor(), 1);		// the chosen one
	f.press({Btn::B});
	CHECK(f.app->modal() == Modal::Output && f.app->modalCursor() == 1);
	f.press({Btn::Up, Btn::A});
	CHECK(f.app->modal() == Modal::None && !f.app->state().cast && !out.cast && out.moved);
	EQ(f.app->state().speaker.name, std::string("Office"));
	int before = out.chosen;
	f.tapRect(lay::output);
	f.press({Btn::A});
	EQ(out.chosen, before);		// it was this device already
	f.press({Btn::Start, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::Down, Btn::A});
	CHECK(f.app->modal() == Modal::Exit);
	f.press({Btn::B});

	// No button for TV, whose sound stays here, and nothing at all without the sender program
	f.press({Btn::Select, Btn::L, Btn::A});
	f.playing();
	CHECK(f.app->playback().channel().kind == Kind::TV && !f.app->showsOutput());
	f.tapRect(lay::output);
	CHECK(f.app->modal() == Modal::None);
	out.can = false;
	launch();
	f.press({Btn::Start});
	EQ(f.app->modalCount(), 7);
	CHECK(!f.app->canCast());
	f.tapRect(lay::modalRow(4));
	f.tapRect(lay::modalRow(App::SoundRow));
	CHECK(f.app->modal() == Modal::Sound && f.app->modalCount() == 2);

	// A damaged or edited address is not used
	State s;
	CHECK(State::fromJson("{\"version\":1,\"airplay\":{\"on\":true,\"id\":\"a\",\"name\":\"b\",\"host\":\"--dacp\",\"port\":7000}}", s) && !s.cast && s.speaker.id.empty());
	CHECK(State::fromJson("{\"version\":1,\"airplay\":{\"on\":true,\"id\":\"a\",\"name\":\"b\",\"host\":\"10.0.0.1\",\"port\":7000}}", s) && s.cast);
}

int main()
{
	testStream();
	testM3u();
	testTextJson();
	testFirstRun();
	testKeepPlaying();
	testListKeys();
	testChannelStep();
	testSwitching();
	testRetry();
	testStallAndStable();
	testPersistence();
	testReload();
	testFavoritesRecent();
	testMenusAndExit();
	testUpdate();
	testLanguage();
	testTheme();
	testSystemAccent();
	testFill();
	testVisuals();
	testVolumeCard();
	testMenuSounds();
	testSearchKey();
	testSearch();
	testSleep();
	testHttp();
	testPhone();
	testListText();
	testLists();
	testListDialogs();
	testFreeTv();
	testTwins();
	testTwinNames();
	testSpareAddress();
	testRadioBrowser();
	testListsByPhone();
	testListPlayed();
	testListMeanwhile();
	testBigList();
	testSuspendAndScreenOff();
	testMdns();
	testOutput();
	testBluetooth();
	printf("%d개 확인, %d개 실패\n", checks, fails);
	return fails ? 1 : 0;
}
