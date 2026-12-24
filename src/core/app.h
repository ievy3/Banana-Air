// 앱의 상태와 조작. 화면을 그리는 코드와 SDL을 모르고, 시각은 밖에서 받는다.
#pragma once
#include "cue.h"
#include "layout.h"
#include "playback.h"
#include "search.h"
#include "state.h"
#include <functional>
#include <unordered_map>

namespace ba
{
	enum class Btn { None, A, B, X, Y, L, R, Up, Down, Left, Right, Start, Select };
	enum class Screen { List, Player };
	enum class Modal { None, Menu, Groups, Detail, Settings, Report, Exit, Phone, Delete, Credits, Search };
	enum class Touch { Down, Move, Up };
	enum class PanelsOff { None, Bottom, Both };

	struct Group { std::string key, name; int count; };	// key는 저장하는 값, name은 화면에 보이는 이름

	class App
	{
	public:
		App(IPlayer& player, Storage& storage);

		void start(int64_t now);
		void button(Btn b, int64_t now);
		void touch(Touch t, int x, int y, int64_t now);	// 아래 화면의 논리 좌표
		void tick(int64_t now);
		void suspend(int64_t now);	// 덮개를 닫거나 절전에서 돌아옴: 연결을 닫고 정지 상태로
		void shutdown();			// 상태를 저장하고 재생을 닫는다
		bool quitting() const { return quit; }
		std::function<void(Cue, int volume)> onCue;		// 메뉴 소리. 버튼이나 터치 한 번에 많아야 하나
		// 음량을 바꾼 직후 위 화면에 잠깐 보인다. 기기의 볼륨 버튼은 BananaOS가 처리하고, 앱은 바뀐 값만 받아 보여 준다
		struct VolumeCard { int percent = -1; bool device = false; };		// -1이면 보이지 않는다
		void showVolume(bool device, int percent, int64_t now);
		const VolumeCard& volumeCard() const { return card; }
		static constexpr int SoundsRow = 4, SleepRow = 5, CreditsRow = 6;	// 설정의 줄
		int sleepLeft() const { return sleepShown; }	// 취침 타이머가 끝날 때까지 남은 분. 0이면 꺼져 있다
		bool sleepSoon() const { return soonUntil > 0; }	// 끝나기 1분 전의 알림. 아래 화면이 꺼져 있을 수 있어 위 화면에도 보인다

		// ---- 화면이 읽는 값
		const std::vector<Channel>& channels() const { return all; }
		const Channel* find(const std::string& id) const;
		const std::vector<int>& rows() const { return view[(int)st.tab]; }	// 현재 탭에 보이는 채널
		int cursor() const { return cur[(int)st.tab]; }
		float scroll() const { return scrollY[(int)st.tab]; }	// 목록이 밀린 논리 픽셀
		Tab tab() const { return st.tab; }
		const std::string& group() const { return st.tabs[(int)st.tab].group; }	// 빈 값은 전체
		std::string groupName() const { return group().empty() ? tr(S::GroupAll) : groupLabel(group()); }
		std::vector<Group> groups() const;		// 첫 항목은 전체
		bool favorite(const std::string& id) const;
		bool isCurrent(const Channel& c) const { return pb.hasChannel() && pb.channel().id == c.id; }
		const Playback& playback() const { return pb; }
		bool canStep() const;
		int orderIndex() const, orderCount() const;
		Screen screen() const { return scr; }
		Modal modal() const { return mod; }
		int modalCursor() const { return modCur; }
		int modalTop() const { return modTop; }
		std::vector<std::string> modalItems() const;	// 검색 결과는 finder()에 있다
		int modalCount() const { return mod == Modal::Search ? (int)look.found().size() : (int)modalItems().size(); }
		int modalRows() const { return mod == Modal::Search ? (look.korean() ? 3 : 4) : lay::ModalRows; }	// 한 번에 보이는 행
		const Search& finder() const { return look; }
		int letter() const { return keysOn ? keyCur : -1; }		// 검색 자판의 커서. 결과에 있으면 -1
		const Channel* detail() const { return detailSet ? &detailCh : nullptr; }
		const std::vector<Issue>& issues() const { return problems; }
		const State& state() const { return st; }
		const std::string& toast() const { return toastText; }
		PanelsOff panelsOff() const { return off; }
		int64_t startedAt() const { return playStart; }	// 첫 출력 시각(채널명을 3초 보여 준다)
		const std::string& folder() const { return storage.dir; }
		bool writable() const { return canWrite; }
		bool emptyLibrary() const { return all.empty(); }
		int pressed() const { return pressTarget; }		// 손가락이 누르고 있는 곳(hit 값)
		const char* primaryLabel() const;		// 정지, 취소, 다시 보기, 다시 듣기, 다시 시도
		std::string status() const;
		// 바뀔 때마다 늘어난다. 화면은 이 값이 달라졌을 때만 다시 그린다
		unsigned revision() const { return rev; }

		// 버튼과 터치가 함께 쓰는 동작
		void playSelected(int64_t now);
		void step(int dir, int64_t now);
		void toggle(int64_t now);				// 재생 화면의 A
		void reload(int64_t now, bool first = false);

		// ---- 휴대폰에서 넣은 채널. phone-tv.m3u와 phone-radio.m3u에만 쓰고 사용자가 만든 파일은 바꾸지 않는다
		struct Added
		{
			int added = 0, updated = 0, same = 0, kept = 0;		// kept: 사용자의 파일에 다른 주소로 있어 바꾸지 않은 것
			std::vector<std::string> names, keptNames;			// 이미 있던 채널의 이름. 앞의 몇 개만
			std::string keptFile;
			S error = S::None;					// 있으면 아무것도 바꾸지 않은 것이다
		};
		Added addChannels(std::vector<Channel> list, int64_t now);
		bool deleteAdded(std::string id, int64_t now);	// 목록 안의 글을 넘겨도 되게 값으로 받는다
		bool clearAdded(int64_t now);
		bool isAdded(const Channel& c) const;	// 지금 목록에서 휴대폰 파일에 있는 채널인지
		// 휴대폰으로 열 주소. 기기가 Wi-Fi에 연결되어 있지 않으면 빈 값
		void setPhone(const std::string& url) { if (url != phoneUrl) { phoneUrl = url; rev++; } }
		const std::string& phone() const { return phoneUrl; }

		// 터치 판정 값
		enum Hit { HNone = 0, HTab = 100, HNow = 200, HGroup, HControl = 300, HKey = 400, HFoot = 500, HVolume = 600,
			HModalClose = 700, HDelete = 710, HErase, HLetter = 720, HModal = 1000, HConfirm = 800, HEmpty = 900, HRow = 100000, HStar = 200000 };

	private:
		static constexpr int SoundStep = 20;	// 메뉴 소리 음량의 한 칸
		static constexpr int Files = 4;		// tv.m3u, phone-tv.m3u, radio.m3u, phone-radio.m3u
		void adopt(bool first);				// 파일마다 읽은 결과를 한 목록으로 합친다
		bool savePhone(int file, const std::string& text);
		void focus(const std::string& id);	// 그 채널이 있는 탭과 행으로
		void rebuild();						// 필터와 정렬을 다시 계산하고 커서를 ID로 되돌린다
		void remember();					// 현재 탭의 커서를 저장할 상태로 옮긴다
		void setCursor(int i);
		void moveCursor(int d);
		void setTab(int t, int64_t now);
		void toggleFavorite(const std::string& id, int64_t now);
		void setVolume(int v, int64_t now);
		void press(Btn b, int64_t now);
		void finger(Touch t, int x, int y, int64_t now);
		void ring(bool onAir);
		void openModal(Modal m, int64_t now);
		void closeModal();
		void modalButton(Btn b, int64_t now);
		void modalPick(int i, int64_t now);
		void changeSetting(int i, int dir, bool wrap, int64_t now);
		void searchButton(Btn b, int64_t now);
		void typeLetter(int i);
		void eraseLetter();
		void setSleep(int step, int64_t now);
		void wake(int64_t now);				// 꺼 둔 화면을 켠다
		void back(int64_t now);
		void say(const std::string& s, int64_t now, int ms = 2600);
		void dirty(int64_t now) { rev++; if (!saveAt) saveAt = now + 1000; }
		void startPlaying(const Channel& c, int64_t now);
		std::vector<std::string> currentOrder() const;
		int hit(int x, int y) const;
		void tap(int h, int64_t now);
		float maxScroll() const;
		void keepVisible();
		void settle();						// 미끄러지던 목록을 행에 맞춰 세우고, 커서를 보이는 행으로 옮긴다
		void screenOff(int64_t now);

		Storage& storage;
		IPlayer& player;
		Playback pb;
		State st;
		ParseResult parts[Files];
		std::vector<Channel> all;
		std::unordered_map<std::string, int> byId;
		std::vector<Issue> problems;
		std::string phoneUrl;
		std::vector<std::string> phoneNew;	// 이번에 넣은 채널. 목록을 넣었으면 그 첫 채널만
		bool orderAll = false;				// 그룹으로 거르지 않은 목록에서 시작한 방송인지
		std::vector<int> view[TabCount];
		int cur[TabCount] = {};
		float scrollY[TabCount] = {};

		Screen scr = Screen::List;
		Modal mod = Modal::None;
		int modCur = 0, modTop = 0;
		Search look;
		int keyCur = 0;
		bool keysOn = true;
		int sleepStep = 0, sleepShown = 0;
		int64_t sleepAt = 0, soonUntil = 0;
		bool slept = false;					// 취침 타이머가 끈 뒤 아직 아무도 켜지 않았다
		Channel detailCh;
		bool detailSet = false;
		VolumeCard card;
		int64_t cardUntil = 0;
		std::string toastText;
		int64_t toastUntil = 0, saveAt = 0, playStart = 0;
		PanelsOff off = PanelsOff::None;
		bool quit = false, canWrite = true, saveFailed = false;
		unsigned rev = 1;
		Cue heard = Cue::None;				// 이번 조작의 소리. 나중에 정한 것이 이긴다

		// 터치
		int pressTarget = 0, downX = 0, downY = 0, lastY = 0;
		bool touching = false, dragging = false, swallow = false;
		float dragFrom = 0, velocity = 0;
		int64_t lastMove = 0, lastTick = 0;
	};
}
