// 기기마다 다른 것: 패널 두 개, 버튼, 아래 화면의 터치, 덮개와 절전, 배터리와 Wi-Fi, 화면 끄기, 데이터 폴더.
#pragma once
#include "core/app.h"
#include "ui/views.h"
#include <SDL.h>
#include <string>
#include <vector>

namespace ba
{
	struct TouchEvent { Touch type; int x, y; };	// 논리 좌표

	class Platform
	{
	public:
		~Platform();
		// size는 창 모드의 패널 크기(0이면 640x480). 실패하면 이유를 기록하고 false
		bool open(int w, int h);
		void close();
		bool device() const { return kms; }		// 기기(KMSDRM)에서 도는지
		SDL_Window *top = nullptr, *bottom = nullptr;

		Btn button(const SDL_Event& e, bool& down);
		bool touch(const SDL_Event& e, TouchEvent& t);	// 창 모드의 마우스, 터치 장치를 못 찾은 기기의 SDL 터치
		void pollTouch(std::vector<TouchEvent>& out);	// 기기의 아래 터치스크린
		bool woke();		// 덮개를 닫았거나 절전에서 돌아왔으면 한 번 true
		static bool terminated();
		SysInfo info();
		int volumeKey();	// 볼륨 버튼으로 바뀐 기기 음량(0~100). 그사이 바뀌지 않았으면 -1
		MediaKey mediaKey(bool blue);	// a button of the Bluetooth device, once per press. blue: one is connected
		void panels(PanelsOff off);
		static std::string dataFolder();
		static std::string assetFolder();

	private:
		void openTouch();
		void openLid();
		bool kms = false;
		int touchFd = -1, minX = 0, maxX = 1, minY = 0, maxY = 1, rawX = 0, rawY = 0, slot = 0;
		bool rawDown = false, wasDown = false, moved = false, sdlDown = false;
		std::vector<int> lidFds;
		int mediaFd = -1;
		Uint32 mediaAt = 0;
		PanelsOff nowOff = PanelsOff::None;
		SysInfo sys;
		int64_t sysAt = -100000;
		int64_t osdFile = 0, osdSec = 0, osdNsec = 0;
		bool osdSeen = false;
	};
}
