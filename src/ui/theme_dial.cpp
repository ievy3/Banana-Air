// 다방 주파수: 월넛 바탕에 구리 테두리와 황동 눈금. 시안은 design/b-dial
#include "theme.h"

namespace ba
{
	namespace
	{
		struct Dial : Theme
		{
			Dial()
			{
				Bg = rgb(0x2D1E1C); Line = rgb(0x926648); Dim = rgb(0x50332A); Teal = rgb(0x603C2B); TealHot = rgb(0x73462E); Track = rgb(0xB79059);
				Gold = rgb(0xF2BD67); Key = rgb(0xFFD28A); Yellow = rgb(0xFFDB70); Cream = rgb(0xFFECC5); Mint = rgb(0xA8EFBE); Gray = rgb(0xD1B391);
				Orange = rgb(0xFFA080); Pick = rgb(0xE1AE6C); Red = rgb(0xA62729); Ink = rgb(0x281914); Muted = rgb(0xCBA98B); Surface = rgb(0x3F2922);
				Accent = rgb(0xE49254); Edge = rgb(0x996343); Main = rgb(0xF1C68B);
				brightPick = true; tabText = Ink; tabBg = Main; clock = Gold; badge = Gold;
				sub = Dim;
				song = Gold; barOff = Dim; radioBg = Bg;
				lift = 2;
				titleX = 38; titleW = 430; orderX = 596; starX = 592;
			}

			void topBar(Canvas& c, bool overlay) const override
			{
				c.fill({0, 0, 640, 46}, veil(Surface, overlay));
				c.fill({0, 46, 640, 2}, Edge);
			}
			void bottomBar(Canvas& c, bool overlay) const override { c.fill({0, 432, 640, 48}, veil(Surface, overlay)); }

			// 라디오의 스피커 살과 주파수 바늘
			void backdrop(Canvas& c, int cy, bool failed) const override
			{
				for (int x : {90, 410}) for (int i = 0; i < 7; i++) c.fill({x + 2, cy - 24 + 8 * i, 136, 4}, Dim);
				for (int x : {189, 437}) c.fill({x, cy - 30, 4, 60}, failed ? Orange : Gold);
				c.fill({204, cy + 76, 232, 2}, Edge);
			}

			void tabBar(Canvas& c) const override { c.fill({16, 54, 608, 2}, Edge); }
			void tab(Canvas& c, Rect t) const override { button(c, {t.x + 6, t.y + 2, t.w - 12, 42}, Face::Main, false); }
			void nowPanel(Canvas& c, Rect r) const override { c.box(r, Surface); }
			void field(Canvas& c, Rect r, bool pressed) const override
			{
				c.box(r, Edge);
				c.box(inset(r, 2), pressed ? TealHot : Surface);
			}
			void row(Canvas& c, const Row& r) const override
			{
				if (r.cursor) cursor(c, r.r);
				else if (r.pressed) c.fill(r.r, Dim);
				else if (r.striped && r.index % 2 == 0) c.fill({r.r.x + 2, r.r.y - 1, r.r.w - 2, 46}, Surface);
				if (r.line.h) rule(c, r.line);
			}
			// 번호를 새긴 작은 명판
			void number(Canvas& c, int cx, int cy, const std::string& n, const Row& r) const override
			{
				c.box({cx - 26, cy - 16, 50, 32}, r.playing ? Mint : r.cursor ? Ink : Dim);
				c.text(n, cx, cy, Font::Small, r.playing ? Ink : r.cursor ? Gold : Cream, Align::Center);
			}

			void playerHead(Canvas& c, bool, bool star) const override
			{
				c.box({20, 14, 600, 90}, Edge);
				c.box({23, 17, 594, 84}, Surface);
				for (int i = 0; i < (star ? 4 : 5); i++) c.fill({486 + 22 * i, 30, 14, 6}, Edge);
			}
			// 눈금판 위의 바늘
			void volume(Canvas& c, Rect b, int percent) const override
			{
				int marks = b.w < 300 ? 20 : 50;		// 위 화면의 짧은 막대에서는 눈금이 붙어 보인다
				c.box({b.x, b.y - 3, b.w, 36}, Ink);
				c.box({b.x + 2, b.y - 1, b.w - 4, 32}, Track);
				for (int i = 0; i <= marks; i++) c.fill({b.x + 4 + (i * (b.w - 10) + marks / 2) / marks, b.y - 1, 2, i % 5 ? 9 : 17}, Ink);
				c.fill({b.x + 4, b.y + 22, b.w - 8, 2}, Ink);
				int x = b.x + std::min(b.w - 8, std::max(0, b.w * percent / 100 - 4));
				c.fill({x, b.y - 6, 8, 42}, Ink);
				c.fill({x + 2, b.y - 6, 4, 42}, Orange);
			}
			// 실물 라디오처럼 단축키를 위에, 하는 일을 아래에 새긴다
			void key(Canvas& c, Rect r, Face f, const Cap& k) const override
			{
				button(c, r, f, k.pressed);
				bool main = f == Face::Main && !k.pressed;
				int x = r.x + r.w / 2;
				Color col = k.dead ? Muted : main ? Ink : Key;
				if (k.key) c.text(k.key, x, r.y + 18, Font::Small, col, Align::Center);
				else c.pixels(k.arrow, x, r.y + 18, col);
				c.fill({r.x + 13, r.y + 31, 90, 2}, main ? Edge : Line);
				c.text(k.label, x, r.y + 50, k.font, ink(f, k.pressed, k.dead), Align::Center, r.w - 4);
			}
			void infoPanel(Canvas& c) const override { c.box({20, 364, 600, 42}, Surface); }
			void footMark(Canvas& c) const override { for (int i = 0; i < 12; i++) c.box({30 + 16 * i, 426, 6, 22}, Dim); }

			void button(Canvas& c, Rect r, Face f, bool pressed) const override
			{
				bool main = f == Face::Main;
				c.box(r, Ink);
				c.box({r.x, r.y, r.w, r.h - 4}, main ? Gold : Edge);
				c.box({r.x + 2, r.y + 3, r.w - 4, r.h - 9}, fillOf(f, pressed));
				c.fill({r.x + 6, r.y + 1, r.w - 12, 2}, main ? Cream : f == Face::Normal ? Accent : Edge);
			}
			void cursor(Canvas& c, Rect r) const override
			{
				c.box(r, Pick);
				for (int x : {r.x + 4, r.x + r.w - 8}) c.fill({x, r.y + 3, 4, r.h - 6}, Red);
			}
			void rule(Canvas& c, Rect r) const override { c.dashes(r, Edge); }
			void emblem(Canvas& c, int x, int y) const override
			{
				c.fill({x, y + 6, 24, 4}, Gold);
				c.fill({x, y + 13, 24, 2}, Accent);
			}
			void modalHead(Canvas& c) const override { rule(c, {16, 72, 608, 2}); }
			void modalFoot(Canvas& c) const override { c.fill({24, 434, 592, 2}, Edge); }
		};
	}

	const Theme& dialTheme() { static const Dial t; return t; }
}
