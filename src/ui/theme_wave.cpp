// 파도 클럽: 코발트 바탕에 계단처럼 깎은 모서리와 물빛 커서. 시안은 design/c-wave
#include "theme.h"

namespace ba
{
	namespace
	{
		struct Wave : Theme
		{
			Wave()
			{
				Bg = rgb(0x132966); Line = rgb(0x4967A8); Dim = rgb(0x203D80); Teal = rgb(0x25499A); TealHot = rgb(0x3056A1); Track = rgb(0x081B4C);
				Gold = rgb(0xFFE25B); Key = rgb(0xFFEA80); Yellow = rgb(0xFFDF46); Cream = rgb(0xF4FCFF); Mint = rgb(0x6BF7F1); Gray = rgb(0xB2CBFB);
				Orange = rgb(0xFFAEAB); Pick = rgb(0x78F4FF); Red = rgb(0xAA244D); Ink = rgb(0x091C4E); Muted = rgb(0xB0C4EE); Surface = rgb(0x0B2056);
				Accent = rgb(0xFF7492); Edge = rgb(0x5483DF); Main = rgb(0xFFE25B);
				brightPick = true; tabText = Ink; tabBg = Main; clock = Cream; badge = Mint;
				sub = Dim;
				song = Mint; barOff = Line; radioBg = Surface;
				lift = 2;
				rowX = 32; markShift = 8;
			}

			void topBar(Canvas& c, bool overlay) const override
			{
				c.fill({0, 0, 640, 48}, veil(Surface, overlay));
				emblem(c, 210, 14);
			}
			void bottomBar(Canvas& c, bool overlay) const override { c.fill({0, 432, 640, 48}, veil(Surface, overlay)); }

			// 구름과 반짝이는 물결
			void backdrop(Canvas& c, int cy, bool) const override
			{
				static const int cloud[4][2] = {{30, -75}, {460, 7}, {120, 28}, {540, -46}};
				for (auto& p : cloud)
				{
					int x = p[0], y = cy + p[1];
					c.fill({x + 8, y, 52, 12}, Dim);
					c.fill({x, y + 4, 68, 4}, Dim);
					c.steps({x + 12, y - 10, 36, 18}, Dim);
				}
				static const int light[5][2] = {{150, -56}, {214, 38}, {460, -40}, {536, 54}, {80, 28}};
				for (int i = 0; i < 5; i++) c.pixels(art::spark, light[i][0], cy + light[i][1], i % 4 ? Mint : Gold);
			}

			void tabBar(Canvas& c) const override
			{
				c.fill({0, 0, 640, 54}, Surface);
				c.fill({0, 54, 640, 2}, Track);
			}
			void tab(Canvas& c, Rect t) const override { button(c, {t.x + 6, t.y + 2, t.w - 12, 42}, Face::Main, false); }
			void nowPanel(Canvas&, Rect) const override {}
			void field(Canvas& c, Rect r, bool pressed) const override { button(c, {r.x, r.y, r.w, r.h + 4}, Face::Sub, pressed); }
			void row(Canvas& c, const Row& r) const override
			{
				if (r.cursor) cursor(c, r.r);
				else c.steps(r.r, r.pressed ? Dim : r.playing ? Teal : Surface);
			}
			void number(Canvas& c, int cx, int cy, const std::string& n, const Row& r) const override
			{
				c.text(n, cx, cy, Font::Body, r.cursor ? Ink : r.playing ? Mint : Gray, Align::Center);
			}

			void playerHead(Canvas& c, bool, bool star) const override
			{
				c.fill({0, 0, 640, 100}, Surface);
				c.fill({0, 100, 640, 4}, Teal);
				emblem(c, star ? 548 : 582, 27);
			}
			// 스무 칸으로 나누고, 손잡이는 실제 음량에 둔다
			void volume(Canvas& c, Rect b, int percent) const override
			{
				c.steps({b.x, b.y - 2, b.w, 32}, Track);
				int step = (b.w - 12) / 20;
				for (int i = 0; i < 20; i++) c.box({b.x + 6 + step * i, b.y + 4, step - 4, 20}, i * 5 >= percent ? Dim : i < 10 ? Mint : Gold);
				c.fill({b.x + std::min(b.w - 8, std::max(0, b.w * percent / 100 - 4)), b.y - 5, 8, 38}, Cream);
			}
			void key(Canvas& c, Rect r, Face f, const Cap& k) const override
			{
				button(c, r, f, k.pressed);
				int x = r.x + r.w / 2, half = k.key && k.key[1] ? 42 : 21;
				Color col = k.dead ? Muted : f == Face::Main ? Gold : Mint;
				c.text(k.label, x, r.y + 22, k.font, ink(f, k.pressed, k.dead), Align::Center, r.w - 4);
				c.box({x - half, r.y + 37, half * 2, 26}, Track);
				if (k.key) c.text(k.key, x, r.y + 50, Font::Small, col, Align::Center);
				else c.pixels(k.arrow, x, r.y + 50, col);
			}
			void infoPanel(Canvas& c) const override { c.steps({20, 364, 600, 42}, Surface); }
			void footMark(Canvas& c) const override { emblem(c, 30, 426); }

			// 윗면과 아래 턱을 나눈 버튼
			void button(Canvas& c, Rect r, Face f, bool pressed) const override
			{
				bool main = f == Face::Main;
				c.steps(r, Track);
				c.steps({r.x, r.y, r.w, r.h - 5}, main ? Gold : f == Face::Foot ? Line : Edge);
				c.steps({r.x + 2, r.y + 4, r.w - 4, r.h - 11}, fillOf(f, pressed));
				if (main) c.fill({r.x + 10, r.y + 2, r.w - 20, 4}, Cream);
			}
			void cursor(Canvas& c, Rect r) const override
			{
				c.steps(r, Pick);
				c.pixels(art::focus, r.x + 14, r.y + r.h / 2, Ink);
			}
			void panel(Canvas& c, Rect r) const override
			{
				c.steps(r, Edge);
				c.steps(inset(r, 4), Surface);
			}
			void toast(Canvas& c, Rect r, Color fill) const override
			{
				c.steps(r, Edge);
				c.steps(inset(r, 2), fill);
			}
			void rule(Canvas& c, Rect r) const override { c.fill(r, Track); }
			void emblem(Canvas& c, int x, int y) const override
			{
				c.fill({x, y + 4, 8, 8}, Gold);
				c.fill({x + 8, y + 12, 8, 8}, Accent);
				c.fill({x + 16, y + 4, 8, 8}, Mint);
			}
			void modalHead(Canvas& c) const override
			{
				c.fill({0, 0, 640, 72}, Surface);
				c.fill({16, 72, 608, 2}, Track);
			}
			void modalFoot(Canvas& c) const override { c.fill({0, 434, 640, 46}, Surface); }
		};
	}

	const Theme& waveTheme() { static const Wave t; return t; }
}
