// 패널 하나에 그리는 도구. 좌표는 640x480 논리 단위이고, 글꼴과 픽셀 그림은 패널 해상도의 정수배로 그린다.
// setModern을 켜면(검정과 흰색 테마) 윤곽선 글꼴과 부드러운 기호를 패널 해상도로 그린다.
#pragma once
#include "core/layout.h"
#include "player/player.h"
#include <SDL.h>
#include <list>
#include <map>
#include <string>
#include <unordered_map>

typedef struct FT_LibraryRec_* FT_Library;
typedef struct FT_FaceRec_* FT_Face;

namespace ba
{
	struct Color { uint8_t r, g, b, a = 255; };
	constexpr Color rgb(uint32_t v, uint8_t a = 255) { return {(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v, a}; }

	// 픽셀 테마는 글자 크기 셋을 갈무리로 그린다. 갈무리에 없는 한자가 든 글과 중국어 문구는 글 전체를 Han으로 바꿔 그린다
	enum class Font { Small, Body, Title, Han, HanTitle };
	enum class Align { Left, Center, Right };

	// 글꼴 파일은 두 패널이 함께 쓴다
	class Fonts
	{
	public:
		~Fonts();
		bool load(const std::string& dir);
		struct Glyph { int w = 0, h = 0, left = 0, top = 0, advance = 0; std::vector<uint8_t> bits; };
		const Glyph& glyph(Font f, uint32_t cp, int size = 0);
		int above(Font f) const { return mid[file(f)][0]; }	// 기준 글자('가', '国')의 위쪽 끝(기준선에서)
		int height(Font f) const { return mid[file(f)][1]; }
		Font pick(const std::string& s, Font f);	// 이 글에 맞는 글꼴
		bool has(Font f, uint32_t cp, bool smooth = false) const;
		unsigned simplified(unsigned glyph);		// 윤곽선 글꼴에서 간체 자형의 글리프. 따로 없으면 그대로
	private:
		FT_Library lib = nullptr;
		FT_Face sans = nullptr;
		std::vector<std::unordered_map<uint16_t, uint16_t>> forms;	// 간체 자형으로 바꾸는 표. 차례로 거친다
		bool formsRead = false;
		std::unordered_map<int, std::unordered_map<uint32_t, Glyph>> scaled;	// 픽셀 크기마다. 간체 자형은 음수 크기에 둔다
		static constexpr int Files = 4;
		static int file(Font f) { return f < Font::Han ? (int)f : 3; }
		FT_Face face[Files] = {};
		int mid[Files][2] = {};
		std::unordered_map<uint32_t, Glyph> cache[Files];
	};

	class Canvas
	{
	public:
		Canvas(SDL_Window* win, Fonts& fonts, bool vsync);
		~Canvas();
		bool ok() const { return ren != nullptr; }
		bool loadImage(const std::string& name, const std::string& path, bool smooth = false);

		void setModern(bool on) { modern = on; }
		void begin(Color bg);
		void end();
		bool capture(const std::string& path);	// end 전에 부른다. BMP로 저장
		void clip(const Rect* r);

		void fill(Rect r, Color c);
		void roundRect(Rect r, Color c, int radius);
		void box(Rect r, Color c);					// 모서리를 한 칸 비운 면. setModern이면 둥근 면
		int width(const std::string& s, Font f);	// 논리 단위
		// cy는 글자의 가운데 높이. maxW를 넘으면 글자 경계에서 줄이고 …을 붙인다. 그린 너비를 돌려준다
		int text(const std::string& s, int x, int cy, Font f, Color c, Align a = Align::Left, int maxW = 0);
		std::string fit(const std::string& s, Font f, int maxW);
		// 여러 줄로 나눈 글을 한 글꼴로 그리려면 나누기 전에 이것으로 정해 둔다
		Font pick(const std::string& s, Font f) { return modern ? f : fonts.pick(s, f); }
		std::vector<std::string> wrap(const std::string& s, Font f, int maxW, int maxLines);
		// '#'이 칠하는 칸인 픽셀 그림. 가운데 좌표를 받는다
		void pixels(const char* const* rows, int cx, int cy, Color c, int scale = 1);
		void image(const std::string& name, Rect r);
		// A picture that is drawn by OpenGL and changes all the time: the radio visuals. Off: live() draws nothing and returns false
		void setLive(bool on, SDL_Texture* t, SDL_Rect part) { liveOn = on; liveTex = t; livePart = part; }
		bool hasLive() const { return liveOn; }
		bool live(Rect r);
		SDL_Renderer* renderer() const { return ren; }
		void icon(int cx, int cy, int size);		// 크기에 맞는 원본을 골라 정수배로
		void video(const Picture& p, bool fresh, Rect area, bool cover = false);		// cover: 비율을 지키며 area를 채우고 넘치는 쪽을 자른다
		void bars(int x, int base, int n, float level, Color on, Color off, bool mirror);

	private:
		SDL_Rect px(Rect r) const;
		bool modern = false;
		const Fonts::Glyph& glyph(Font f, uint32_t cp);
		int unitOf(Font f) const { return modern ? 1 : f == Font::HanTitle ? unit * 3 / 2 : unit; }	// 글꼴 한 칸의 픽셀 수
		SDL_Texture* textTexture(const std::string& s, Font f, int& w, int& h);

		SDL_Window* win;
		SDL_Renderer* ren = nullptr;
		Fonts& fonts;
		int W = 640, H = 480, offX = 0, offY = 0, unit = 2;		// unit: 픽셀 그림 한 칸
		double scale = 1;
		struct Tex { SDL_Texture* t; int w, h; };
		std::map<std::string, Tex> images;
		struct TextEntry { SDL_Texture* t; int w, h; unsigned used; };
		std::unordered_map<std::string, TextEntry> texts;
		unsigned tick = 0;
		bool liveOn = false;
		SDL_Texture* liveTex = nullptr;
		SDL_Rect livePart{};
		SDL_Texture* yuv = nullptr;
		int yuvW = 0, yuvH = 0;
	};
}
