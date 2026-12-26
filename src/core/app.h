// 앱의 상태와 조작. 화면을 그리는 코드와 SDL을 모르고, 시각은 밖에서 받는다.
#pragma once
#include "bluetooth.h"
#include "cue.h"
#include "fetcher.h"
#include "layout.h"
#include "lists.h"
#include "playback.h"
#include "receiver.h"
#include "search.h"
#include "state.h"
#include "update.h"
#include <functional>
#include <memory>
#include <unordered_map>

namespace ba
{
	enum class Btn { None, A, B, X, Y, L, R, Up, Down, Left, Right, Start, Select };
	enum class Screen { List, Player };
	enum class Modal { None, Menu, Groups, Detail, Settings, Report, Exit, Phone, Delete, Credits, Search, Add, Countries, List, DropList, About, General, Display, Sound, Output, Receivers, Blue, BlueOn, BlueSwap };
	enum class Touch { Down, Move, Up };
	enum class PanelsOff { None, Bottom, Both };
	enum class Upd { Off, Idle, Looking, Latest, Found, Loading, Ready, Failed };	// 새 버전. Off는 스스로 바꿀 수 없는 앱

	struct Group { std::string key, name; int count; };	// key는 저장하는 값, name은 화면에 보이는 이름

	enum class MediaKey { None, Play, Pause, Next, Previous };	// the buttons of Bluetooth headphones and speakers

	class App
	{
	public:
		App(IPlayer& player, Storage& storage, IFetcher* fetcher = nullptr, IUpdater* updater = nullptr, IOutputs* outputs = nullptr, IBluetooth* blue = nullptr);	// 없는 것은 쓰지 않는다

		void start(int64_t now);
		void button(Btn b, int64_t now, bool again = false);		// again: 누르고 있어서 되풀이된 것
		void touch(Touch t, int x, int y, int64_t now);	// 아래 화면의 논리 좌표
		void media(MediaKey k, int64_t now);
		void tick(int64_t now);
		void suspend(int64_t now);	// 덮개를 닫거나 절전에서 돌아옴: 연결을 닫고 정지 상태로
		void shutdown();			// 상태를 저장하고 재생을 닫는다
		bool quitting() const { return quit; }
		std::function<void()> onNextVisual;				// set only when the radio visuals work
		std::function<void(Cue, int volume)> onCue;		// 메뉴 소리. 버튼이나 터치 한 번에 많아야 하나
		// 음량을 바꾼 직후 위 화면에 잠깐 보인다. 기기의 볼륨 버튼은 BananaOS가 처리하고, 앱은 바뀐 값만 받아 보여 준다
		struct VolumeCard { int percent = -1; bool device = false; };		// -1이면 보이지 않는다
		void showVolume(bool device, int percent, int64_t now);
		const VolumeCard& volumeCard() const { return card; }
		static constexpr int GeneralRow = 0, DisplayRow = 1, SoundRow = 2, AboutRow = 3;
		static constexpr Modal SettingsPages[] = {Modal::General, Modal::Display, Modal::Sound, Modal::About};
		static constexpr int ThemeRow = 0, AccentRow = 1, WavesRow = 2;
		static constexpr int SoundsRow = 0, SleepRow = 1, OutputRow = 2;
		static constexpr int UpdateItem = 0, AutoItem = 1, CreditsItem = 2;	// 업데이트와 크레딧 창의 줄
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
		const std::vector<Group>& groups() const;		// 첫 항목은 전체. 나라가 여럿이면 나라별 항목이 뒤에 이어진다
		bool chosen(const Group& g) const;				// 지금 거르고 있는 그룹인지
		bool favorite(const std::string& id) const;
		bool isCurrent(const Channel& c) const { return pb.hasChannel() && pb.channel().id == c.id; }
		const Playback& playback() const { return pb; }
		bool canStep() const;
		// ---- where the sound goes: this device, an AirPlay speaker (radio only) or Bluetooth (everything)
		bool canCast() const { return outputs && outputs->usable(); }
		bool canBlue() const { return blue && blue->usable(); }
		bool hasOutput() const { return canCast() || canBlue(); }
		enum class Out { Device, AirPlay, Blue };
		std::vector<Out> outs() const;			// the rows of the choice
		Out outNow() const { return canCast() && st.cast ? Out::AirPlay : bt.audio.empty() ? Out::Device : Out::Blue; }	// what is chosen
		bool onBlue() const { return !bt.audio.empty() && bt.volume >= 0 && plays(); }	// what is heard comes from a Bluetooth device
		int volume() const { return onBlue() ? bt.volume : st.volume; }		// a Bluetooth device keeps its own
		const BtDevice& picking() const { return bluePick; }	// what Modal::BlueSwap asks about
		const BtState& bluetooth() const { return bt; }		// its devices are the rows of the list, then comes the search
		bool showsOutput() const { return pb.hasChannel() && (canBlue() || (canCast() && pb.channel().kind == Kind::Radio)); }	// the button on the player screen
		std::string outputName() const;			// what is heard now, also when the speaker was lost
		const std::vector<Receiver>& receivers() const { return found; }
		bool foundNone() const { return found.empty() && lateLook; }	// has looked for a while
		std::function<void(const std::string& what)> onOutput;	// for the log

		bool canSkipVisual() const { return onNextVisual && st.waves && st.visuals && pb.state() == PlayState::Playing && pb.channel().kind == Kind::Radio; }
		bool canFill() const { return pb.hasChannel() && pb.channel().kind == Kind::TV; }
		int orderIndex() const { countOrder(); return orderAt; }
		int orderCount() const { countOrder(); return orderN; }
		Screen screen() const { return scr; }
		Modal modal() const { return mod; }
		bool editingSettings() const { return mod == Modal::General || mod == Modal::Display || mod == Modal::Sound; }
		bool asking() const { return mod == Modal::Exit || mod == Modal::Delete || mod == Modal::DropList || mod == Modal::BlueOn || mod == Modal::BlueSwap; }	// 할지 말지 묻는 창
		int modalCursor() const { return modCur; }
		int modalTop() const { return modTop; }
		std::vector<std::string> modalItems() const;	// 검색 결과는 finder()에 있다
		int modalCount() const { return mod == Modal::Search ? (int)look.found().size() : (int)modalItems().size(); }
		int modalRows() const { return mod == Modal::Search ? (look.korean() ? 3 : 4) : lay::ModalRows; }	// 한 번에 보이는 행
		const Search& finder() const { return look; }
		int letter() const { return keysOn ? keyCur : -1; }		// 검색 자판의 커서. 결과에 있으면 -1
		const Channel* detail() const { return detailSet ? &detailCh : nullptr; }
		std::string sourceName(const Channel& c) const;		// 어느 목록에서 왔는지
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

		// ---- 주소로 받은 목록. 받은 글을 카드에 두므로 인터넷 없이도 보이고, 새로 받다가 실패하면 전의 것을 그대로 쓴다
		const std::vector<LinkedList>& lists() const { return links; }
		int listSize(int id) const;							// 그 목록의 채널 수
		const LinkedList* picked() const;					// 창에서 고른 목록
		// 받기 시작한다. 같은 주소의 목록이 있으면 새로 받는 것이다. one이 있으면, 받아 보니 목록이 아닐 때 채널 하나로 넣는다
		bool importList(Kind kind, const std::string& url, const std::string& name, int64_t now, const Channel* one = nullptr);
		void cancelImport(int64_t now);
		bool dropList(int id, int64_t now);
		bool importing() const { return coming.on; }
		const LinkedList& incoming() const { return coming.list; }
		bool importingCurrent() const { return coming.on && pb.hasChannel() && coming.from == pb.channel().id; }	// 재생하려던 주소가 목록이어서 받는 중
		std::string progress() const;						// 지금까지 받은 양
		struct Imported { bool ok = true; std::string text; };
		const Imported& imported() const { return arrived; }	// 마지막으로 받은 결과
		std::function<void(int id, Err e, int channels)> onList;	// 기록용

		// ---- 새 버전. 켤 때 한 번과 사용자가 고를 때만 깃허브에 묻고, 받기와 다시 시작은 사용자가 고를 때만 한다
		bool lookAtStart = true;							// start를 부르기 전에 정한다. 시험할 때는 끈다
		Upd update() const { return upd; }
		const Release& release() const { return news; }		// Found부터 Ready까지
		std::string updateNote() const;						// 지금 상태의 설명
		bool restarting() const { return quit && again; }	// 새 버전을 넣으려고 끄는 것
		std::function<void(const std::string& what)> onUpdate;	// 기록용
		enum class Shelf { IptvOrg, FreeTv, RadioBrowser };	// the public collections, in the order of the rows that open them
		Shelf shelf() const { return place; }				// the one the country window shows
		static const char* shelfName(Shelf s) { return s == Shelf::IptvOrg ? "iptv-org" : s == Shelf::FreeTv ? "Free-TV" : "Radio Browser"; }
		int hiddenIn(int id) const;							// how many channels of that list are not shown because an earlier list has them
		static constexpr int AddRows = 4;		// 채널 추가 창에서 목록보다 앞에 있는 줄
		// 휴대폰으로 열 주소. 기기가 Wi-Fi에 연결되어 있지 않으면 빈 값
		void setPhone(const std::string& url) { if (url != phoneUrl) { phoneUrl = url; rev++; } }
		const std::string& phone() const { return phoneUrl; }

		// 터치 판정 값
		enum Hit { HNone = 0, HTab = 100, HNow = 200, HGroup, HControl = 300, HKey = 400, HFoot = 500, HFill = 550, HVisual = 560, HOutput = 570, HVolume = 600,
			HModalClose = 700, HDelete = 710, HErase, HLetter = 720, HModal = 1000, HConfirm = 800, HEmpty = 900, HRow = 100000, HStar = 200000 };

	private:
		static constexpr int SoundStep = 20;	// 메뉴 소리 음량의 한 칸
		static constexpr int Files = 4;		// tv.m3u, phone-tv.m3u, radio.m3u, phone-radio.m3u
		struct Got { ParseResult list; bool good = false, saved = false; };		// 받은 스레드가 채운다
		struct Coming
		{
			bool on = false, single = false;
			LinkedList list;			// 번호가 0이면 새 목록
			Channel one;				// single이면 목록이 아닐 때 넣을 채널
			std::string from, said;		// 재생하다 목록인 것을 안 채널의 ID, 진행 안내로 띄운 글
			int64_t sayAt = 0;
			std::shared_ptr<Got> got;
		};
		void pollUpdate(int64_t now);
		void lookForUpdate(bool asked);
		void pollOutputs(int64_t now);
		void setOutput(const Receiver* r, int64_t now);
		void pollBlue(int64_t now);
		int outRow(Out o) const;
		void pressUpdate();
		void adopt(bool first);				// 파일마다 읽은 결과를 한 목록으로 합친다
		void follow(const std::unordered_map<std::string, std::string>& was);	// moves saved IDs to the copy of the channel that is shown now
		void renameSaved();					// 옛 버전이 저장한 ID를 지금의 ID로 바꾼다
		void loadLists();
		void pollImport(int64_t now);
		void finishImport(const IFetcher::Result& r, int64_t now);
		void settle(int64_t now);
		void ended(bool ok, const std::string& text, int64_t now, const std::string& brief = "");
		bool saveLists(const std::vector<LinkedList>& v) { return storage.write("lists.json", listsJson(v)); }
		void countOrder() const;
		int section(int i) const;			// 그룹과 나라 창에서 L / R로 건너뛰는 묶음
		void jump(int dir);
		void moveModal(int to);
		void leave(int64_t now);
		bool savePhone(int file, const std::string& text);
		bool takeOut(const std::string& id);	// 휴대폰 파일에서 채널 하나를 뺀다. 이어서 adopt를 부른다
		void focus(const std::string& id);	// 그 채널이 있는 탭과 행으로
		void rebuild();						// 필터와 정렬을 다시 계산하고 커서를 ID로 되돌린다
		void remember();					// 현재 탭의 커서를 저장할 상태로 옮긴다
		void setCursor(int i);
		void moveCursor(int d);
		void setTab(int t, int64_t now);
		void toggleFavorite(const std::string& id, int64_t now);
		void setVolume(int v, int64_t now);
		void press(Btn b, int64_t now);
		void toggleFill(int64_t now);
		void toggleVisualFull(int64_t now);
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
		IFetcher* fetcher;
		IUpdater* updater;
		bool outputFromSettings = false;
		IOutputs* outputs;
		IBluetooth* blue;
		BtState bt;
		BtDevice bluePick;			// chosen while another one plays: asked first
		bool mediaStopped = false;	// stopped from there
		void backToBlue(int64_t now);
		bool plays() const;			// not on an AirPlay speaker
		void useBlue(const BtDevice& d);
		bool blueLooks = false, blueLeft = false;	// blueLeft: the user has sent the sound back here
		std::vector<Receiver> found;
		bool looking = false, lateLook = false;
		bool steered = false;					// the user has moved in the list of speakers
		int64_t lookSince = 0, seekUntil = 0;	// seekUntil: looks for the chosen speaker, whose address may have changed
		Playback pb;
		State st;
		ParseResult parts[Files];
		std::vector<Channel> all;
		std::unordered_map<std::string, int> byId;
		std::unordered_map<std::string, std::string> same;	// ID of a hidden channel -> ID of the one shown for it
		std::vector<Issue> problems;
		std::vector<LinkedList> links;
		std::vector<ParseResult> linked;	// links와 같은 순서
		std::vector<int> hidden;			// 〃. see hiddenIn
		Coming coming;
		Imported arrived;
		std::vector<std::string> codes;		// 나라 창의 순서
		Shelf place = Shelf::IptvOrg;		// 나라 창에서 고르는 곳
		Kind shelfKind() const { return place == Shelf::RadioBrowser ? Kind::Radio : Kind::TV; }
		int landRow() const { return 1 + (int)place; }	// 채널 추가 창에서 그 나라 창을 여는 줄
		int lastRow() const { return links.empty() && !coming.on ? landRow() : modalCount() - 1; }	// 목록이 하나도 없으면 다시 고를 수 있는 줄
		int landLead() const { return shelfKind() == Kind::TV ? 1 : 0; }	// TV에만 맨 앞에 '모든 나라'가 있다. 라디오는 7만 개라 한꺼번에 받지 않는다
		int pickedList = 0;
		// 채널이 만 개를 넘기도 해서, 그릴 때마다 세지 않고 목록이나 순서가 바뀔 때만 다시 센다
		mutable std::vector<Group> groupList;
		mutable int groupTab = -1, orderN = -1, orderAt = -1;
		Upd upd = Upd::Off;
		Release news;
		UpErr updWhy = UpErr::None;
		Err updNet = Err::None;
		bool updAsked = false, again = false;
		S updSay = S::None;					// 목록 화면이 비면 알릴 것
		int updShown = 0;					// 창에 보이는 받은 비율
		int64_t lookAt = 0;
		std::string phoneUrl;
		std::vector<std::string> phoneNew;	// 창을 연 뒤에 넣은 채널. 목록을 넣었으면 그 첫 채널만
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
