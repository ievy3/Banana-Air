// 메뉴 소리의 종류. 방송을 연결하거나 재생하는 동안에는 나지 않는다. 언제 나는지는 app.cpp가, 어떻게 들리는지는 player/speaker.cpp가 정한다.
#pragma once

namespace ba
{
	enum class Cue
	{
		None,
		Move,	// 커서나 음량이 한 칸 움직임
		Tab,	// 탭을 바꿈
		Ok,		// 고름, 창을 엶, 재생 시작, 설정을 바꿈
		Back,	// 닫음, 돌아감
		On,		// 즐겨찾기에 넣음
		Off,	// 즐겨찾기에서 뺌, 채널을 지움
		No		// 할 수 없는 일
	};
	constexpr int CueCount = 8;
}
