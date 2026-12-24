// 심야 항로: 차콜 바탕에 금색 네 모서리와 민트색 불빛. 시안은 design/a-night
#include "theme.h"

namespace ba
{
	namespace
	{
		struct Night : Theme
		{
			Night()
			{
				Bg = rgb(0x10141D); Line = rgb(0x446073); Dim = rgb(0x202C3B); Teal = rgb(0x183440); TealHot = rgb(0x264554); Track = rgb(0x30495A);
				Gold = rgb(0xFFCA60); Key = rgb(0xFFD47D); Yellow = rgb(0xFFDA76); Cream = rgb(0xF2F3E9); Mint = rgb(0x6EF1CA); Gray = rgb(0xA4B6C6);
				Orange = rgb(0xFFA079); Pick = rgb(0x392F26); Red = rgb(0xAB263F); Ink = rgb(0x10141D); Muted = rgb(0x91A3AF); Surface = rgb(0x151F2B);
				Accent = rgb(0x6EF1CA); Edge = rgb(0x395161); Main = rgb(0x6EF1CA);
				tabText = Gold; tabBg = Bg; clock = Cream; badge = Gold;
				sub = Surface;
				song = Mint; barOff = Dim; radioBg = Bg;
				titleX = 40;
			}

			void topBar(Canvas& c, bool overlay) const override
			{
				c.fill({0, 0, 640, 48}, veil(Bg, overlay));
				emblem(c, 210, 16);
			}
			void bottomBar(Canvas& c, bool overlay) const override { c.fill({0, 432, 640, 48}, veil(Bg, overlay)); }

			// 양옆으로 퍼지는 전파
			void backdrop(Canvas& c, int cy, bool failed) const override
			{
				static const int h[13] = {2, 6, 10, 4, 12, 24, 8, 18, 38, 14, 34, 56, 20};
				for (int i = 0; i < 13; i++)
				{
					Color col = i % 4 ? Edge : failed ? Orange : Mint;
					c.fill({222 - 12 * i, cy - h[i] / 2, 4, h[i]}, col);
					c.fill({412 + 12 * i, cy - h[i] / 2, 4, h[i]}, col);
				}
				static const int at[4][2] = {{114, -52}, {480, 60}, {212, 74}, {532, -72}};
				for (auto& s : at) c.pixels(art::spark, s[0], cy + s[1], Line);
			}

			void tabBar(Canvas& c) const override { c.fill({16, 52, 608, 2}, Edge); }
			void tab(Canvas& c, Rect t) const override { c.fill({t.x + 10, 48, t.w - 20, 4}, Gold); }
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
				if (r.line.h) c.fill(r.line, Dim);
			}
			void number(Canvas& c, int cx, int cy, const std::string& n, const Row& r) const override
			{
				c.fill({cx + 22, cy - 10, 2, 20}, Edge);
				c.text(n, cx, cy, Font::Body, r.playing ? Mint : Gray, Align::Center);
			}

			void playerHead(Canvas& c, bool failed, bool) const override
			{
				c.fill({20, 22, 4, 70}, failed ? Orange : Mint);
				c.fill({36, 102, 576, 2}, Dim);
			}
			void volume(Canvas& c, Rect b, int percent) const override
			{
				int w = b.w * percent / 100;
				c.fill({b.x, b.y + 10, b.w, 8}, Track);
				c.fill({b.x, b.y + 10, w, 8}, Mint);
				for (int i = 0; i <= 20; i++) c.fill({b.x + (i * (b.w - 2) + 10) / 20, b.y + 24, 2, i % 5 ? 4 : 8}, Line);
				c.box({b.x + std::min(b.w - 12, std::max(0, w - 6)), b.y - 2, 12, 32}, Gold);
			}
			void key(Canvas& c, Rect r, Face f, const Cap& k) const override
			{
				button(c, r, f, k.pressed);
				bool main = f == Face::Main;
				int x = r.x + r.w / 2;
				Color col = k.dead ? Muted : main ? Mint : Key;
				if (k.key && !k.key[1]) c.box({x - 14, r.y + 40, 28, 28}, main ? Ink : Dim);
				c.text(k.label, x, r.y + 23, k.font, ink(f, k.pressed, k.dead), Align::Center, r.w - 4);
				if (k.key) c.text(k.key, x, r.y + 54, Font::Small, col, Align::Center);
				else c.pixels(k.arrow, x, r.y + 54, col);
			}
			void infoPanel(Canvas& c) const override { c.fill({20, 408, 600, 2}, Dim); }

			void button(Canvas& c, Rect r, Face f, bool pressed) const override
			{
				c.box(r, f == Face::Main ? Mint : f == Face::Foot ? Line : Edge);
				c.box(inset(r, 2), fillOf(f, pressed));
				if (f == Face::Normal) c.fill({r.x + 8, r.y, 18, 2}, Mint);
			}
			void cursor(Canvas& c, Rect r) const override
			{
				c.fill(r, Pick);
				for (int x : {r.x, r.x + r.w - 26}) for (int y : {r.y, r.y + r.h - 4}) c.fill({x, y, 26, 4}, Gold);
				for (int x : {r.x, r.x + r.w - 4}) for (int y : {r.y, r.y + r.h - 12}) c.fill({x, y, 4, 12}, Gold);
			}
			void rule(Canvas& c, Rect r) const override { c.fill(r, Dim); }
			void emblem(Canvas& c, int x, int y) const override
			{
				c.fill({x, y + 6, 4, 4}, Mint);
				c.fill({x + 8, y + 3, 4, 10}, Mint);
				c.fill({x + 16, y, 4, 16}, Gold);
			}
			void modalHead(Canvas& c) const override { c.fill({16, 72, 608, 2}, Dim); }
		};
	}

	const Theme& nightTheme() { static const Night t; return t; }
}
