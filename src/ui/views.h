#pragma once
#include "canvas.h"
#include "core/app.h"

namespace ba
{
	struct SysInfo
	{
		int battery = -1;		// 퍼센트. 모르면 -1
		bool charging = false;
		int wifi = -1;			// 0 꺼짐, 1~3 세기. 모르면 -1
		int hour = 0, minute = 0;
	};

	void drawTop(Canvas& c, const App& app, const IScreenPlayer& player, bool fresh, const SysInfo& sys, int64_t now);
	void drawBottom(Canvas& c, const App& app, int64_t now);
	// 방송이 그대로여도 다시 그려야 하는 시각이 있으면 true(전파 효과, 연결 중 표시, 채널명 3초)
	bool topAnimates(const App& app, int64_t now);
}
