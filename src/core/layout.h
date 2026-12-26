// 아래 화면의 배치(640x480 논리 좌표). 그리기와 터치 판정이 같은 값을 쓴다.
#pragma once

namespace ba
{
	struct Rect
	{
		int x = 0, y = 0, w = 0, h = 0;
		bool has(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
	};

	namespace lay
	{
		constexpr int W = 640, H = 480;
		// 목록: 탭 56, 현재 방송과 그룹 56, 채널 6행 각 48, 조작 80
		constexpr int Rows = 6, RowH = 48, ListY = 112;
		inline Rect tabKey(int side) { return {side ? 588 : 12, 10, 40, 36}; }		// L, R 표시
		inline Rect tab(int i)		// 가장 긴 이름(Favorites)에 맞춰 너비가 다르다
		{
			constexpr int x[] = {60, 160, 280, 440, 580};
			return {x[i], 6, x[i + 1] - x[i], 44};
		}
		constexpr Rect nowBar{0, 56, 440, 56}, groupBox{440, 56, 200, 56}, list{0, ListY, W, Rows * RowH};
		constexpr int StarX = 564;		// 이 오른쪽은 즐겨찾기 별
		inline Rect control(int i) { return {16 + i * 152, 402, 152, 42}; }	// 이전, 정지, 다음, 메뉴
		constexpr Rect hints{0, 446, W, 34};

		// 재생 화면: 음량 막대, 버튼 5열 2행, 아래 줄 4개
		constexpr Rect volume{24, 146, 592, 28}, volumeTouch{12, 132, 616, 54};
		inline Rect key(int i) { return {20 + (i % 5) * 121, 196 + (i / 5) * 82, 116, 76}; }
		inline Rect foot(int i) { return {i == 0 ? 248 : i == 1 ? 370 : 508, 416, i == 1 ? 130 : 114, 44}; }	// 정보, 화면 끄기(말이 길어 넓다), 종료
		constexpr Rect output{170, 97, 300, 34}, outputTouch{160, 92, 320, 40};	// where the radio's sound goes
		inline Rect visual(int i) { return {24 + i * 106, 416, 102, 44}; }	// the radio visuals: next, whole screen
		constexpr Rect fill{24, 416, 208, 44};		// 꽉 채우기. TV일 때만

		// 빈 화면
		inline Rect empty(int i) { return {40 + i % 2 * 284, 330 + i / 2 * 62, 276, 54}; }	// 채널 추가, 다시 읽기, 종료, 메뉴

		// 창: 제목 아래에 행
		constexpr int ModalRows = 7, ModalRowH = 48, ModalY = 84;
		inline Rect modalRow(int i) { return {24, ModalY + i * ModalRowH, 592, ModalRowH}; }
		// 크레딧은 이름과 만든 이가 나란히 들어가면 한 줄, 길면 두 줄로 놓는다. 높이는 세 글자의 너비로 정한다
		constexpr Rect credits{24, 144, 592, 298};
		inline int creditH(int name, int by, int license) { return 12 + name + 12 + by + 16 + license + 12 <= credits.w ? 26 : 44; }
		inline Rect modalClose() { return {516, 14, 104, 46}; }
		// 채널 검색: 제목 자리에 친 글자, 그 아래에 결과와 자판. 한글 첫소리가 있으면 자판이 한 줄 늘고 결과가 한 줄 준다
		constexpr Rect findField{24, 14, 480, 46}, findErase{452, 14, 52, 46};
		constexpr int FindY = 76;
		inline Rect findRow(int i) { return {16, FindY + i * ModalRowH, 608, ModalRowH}; }
		inline Rect findKey(int rows, int i) { return {20 + i % 10 * 60, FindY + rows * ModalRowH + 2 + i / 10 * 44, 60, 44}; }	// 결과가 rows행일 때
		constexpr Rect deleteRow{24, 424, 592, 44};		// 상세 정보에서 휴대폰으로 넣은 채널 지우기
		constexpr Rect qr{24, 82, 296, 296}, qrText{344, 82, 272, 296};
		inline Rect confirm(int i) { return {100 + i * 228, 262, 212, 60}; }	// 취소, 종료
	}
}
