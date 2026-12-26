// 저장하는 상태와 데이터 폴더(카드의 banana/air).
#pragma once
#include "m3u.h"
#include "receiver.h"
#include <string>
#include <vector>

namespace ba
{
	enum class Tab { TV, Radio, Favorites, Recent };
	constexpr int TabCount = 4;
	inline S tabName(int t) { return (S)((int)S::TabTv + t); }	// 표에서 탭 이름 넷이 이 순서로 이어진다
	constexpr size_t RecentMax = 20;

	enum class ThemeId { Night, Dial, Wave, Black, White };	// 심야 항로, 다방 주파수, 파도 클럽, 검정, 흰색. 그리는 코드는 ui/theme_*.cpp
	constexpr int ThemeCount = 5;
	inline S themeName(ThemeId t) { return (S)((int)S::ThemeNight + (int)t); }	// 표에서 이 순서로 이어진다
	const char* themeKey(ThemeId t);			// 저장용: night, dial, wave, black, white

	struct TabState
	{
		std::string id;		// 커서가 있던 채널
		int index = 0;		// 그 채널이 사라졌을 때 쓸 위치
		std::string group;	// 빈 값은 전체, NoGroup은 그룹이 없는 채널
	};

	struct State
	{
		std::vector<std::string> favorites, recent;	// 채널 ID. 최근은 새것이 앞
		std::string last;	// 마지막으로 재생에 성공한 채널
		Tab tab = Tab::TV;
		TabState tabs[TabCount];
		Lang lang = Lang::En;
		int startTab = -1;	// -1은 마지막 탭
		bool waves = true;
		bool updates = true;	// 켤 때 새 버전이 있는지 본다
		bool visuals = true;	// the radio shows the visuals. Off: the theme's picture
		bool visualFull = false;	// the radio visuals take up the whole top screen
		bool fill = false;	// 16:9 방송을 위 화면에 꽉 채운다. 양옆은 잘린다
		ThemeId theme = ThemeId::Night;
		bool systemAccent = true;
		bool cast = false;		// the radio goes to the AirPlay speaker below
		Receiver speaker;		// the last one chosen
		int volume = 60;
		int menuSounds = 60;	// 메뉴 소리의 음량. 0이면 끈다

		std::string toJson() const;
		static bool fromJson(const std::string& text, State& out);
	};

	enum class ReadResult { Ok, Missing, Failed };
	ReadResult readFile(const std::string& path, std::string& out, size_t limit = 16 << 20);

	class Storage
	{
	public:
		explicit Storage(std::string dir) : dir(std::move(dir)) {}
		// 폴더가 없으면 만든다. 쓸 수 있는지 돌려준다
		bool prepare();
		std::string path(const std::string& name) const { return dir + "/" + name; }
		// 손상된 파일은 다른 이름으로 남기고 기본값을 돌려준다. fresh는 상태 파일이 없던 첫 실행
		State loadState(bool& fresh, bool& damaged);
		void keepBroken(const char* name) const;	// state.json을 state.broken-1.json으로
		bool saveState(const State& s) { return write("state.json", s.toJson()); }
		bool write(const std::string& name, const std::string& text) const;	// 임시 파일에 쓴 뒤 바꾼다
		const std::string dir;
	};
}
