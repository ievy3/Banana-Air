#include "canvas.h"
#include "art.h"
#include "core/text.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ft2build.h>
#include FT_FREETYPE_H

namespace ba
{
	Fonts::~Fonts()
	{
		for (auto f : face) if (f) FT_Done_Face(f);
		if (sans) FT_Done_Face(sans);
		if (lib) FT_Done_FreeType(lib);
	}

	bool Fonts::load(const std::string& dir)
	{
		static const char* files[Files] = {"Galmuri9Bitmap-Regular.ttf", "Galmuri11Bitmap-Regular.ttf", "Galmuri14Bitmap-Regular.ttf", "fusion-pixel-12px-proportional-zh_hans.ttf"};
		if (FT_Init_FreeType(&lib)) return false;
		if (FT_New_Face(lib, (dir + "/NotoSansCJKkr-Medium.otf").c_str(), 0, &sans))
		{
			SDL_Log("font: NotoSansCJKkr-Medium.otf");
			return false;
		}
		for (int i = 0; i < Files; i++)
		{
			// 갈무리는 파일에 든 비트맵을 쓰고, 중국어 글꼴은 12픽셀 격자에 맞춘 윤곽선이라 그 크기로만 그린다
			bool han = i == 3;
			if (FT_New_Face(lib, (dir + "/" + files[i]).c_str(), 0, &face[i]) || (han ? FT_Set_Pixel_Sizes(face[i], 0, 12) : !face[i]->num_fixed_sizes || FT_Select_Size(face[i], 0)))
			{
				SDL_Log("font: %s", files[i]);
				return false;
			}
			const Glyph& g = glyph((Font)i, han ? 0x56FD : 0xAC00);
			mid[i][0] = g.top;
			mid[i][1] = std::max(1, g.h);
		}
		return true;
	}

	static bool isHan(uint32_t c) { return (c >= 0x3400 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0x20000 && c <= 0x3FFFF); }

	bool Fonts::has(Font f, uint32_t cp, bool smooth) const { return FT_Get_Char_Index(smooth ? sans : face[file(f)], cp) != 0; }

	Font Fonts::pick(const std::string& s, Font f)
	{
		if (f >= Font::Han) return f;
		bool han = false, missing = false;
		for (size_t i = 0; i < s.size() && !missing;)
		{
			uint32_t c = nextCodepoint(s, i);
			if (c < 0x80) continue;
			han |= isHan(c);
			missing = !has(f, c) && has(Font::Han, c);
		}
		// 한국어 목록의 한자는 갈무리에 있는 만큼 그대로 둔다
		return missing || (han && lang() == Lang::Zh) ? (f == Font::Title ? Font::HanTitle : Font::Han) : f;
	}

	const Fonts::Glyph& Fonts::glyph(Font f, uint32_t cp, int size)
	{
		// 픽셀 글꼴은 원본 한 벌, 윤곽선 글꼴은 패널에서 실제로 그릴 크기마다 저장한다.
		auto& c = size ? scaled[size] : cache[file(f)];
		auto it = c.find(cp);
		if (it != c.end()) return it->second;
		Glyph g;
		FT_Face fc = size ? sans : face[file(f)];
		if (size && FT_Set_Pixel_Sizes(fc, 0, size)) return c[cp] = g;
		FT_UInt gi = FT_Get_Char_Index(fc, cp);
		if (!gi && !size && f >= Font::Han) return c[cp] = glyph(Font::Body, cp);
		if (!gi) gi = FT_Get_Char_Index(fc, 0x25A1);	// □
		int how = size ? FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT : f >= Font::Han ? FT_LOAD_RENDER | FT_LOAD_TARGET_MONO | FT_LOAD_NO_HINTING : FT_LOAD_DEFAULT;
		if (!FT_Load_Glyph(fc, gi, how) && fc->glyph->format == FT_GLYPH_FORMAT_BITMAP)
		{
			FT_GlyphSlot s = fc->glyph;
			g.w = s->bitmap.width;
			g.h = s->bitmap.rows;
			g.left = s->bitmap_left;
			g.top = s->bitmap_top;
			g.advance = (int)(s->advance.x >> 6);
			g.bits.resize(g.w * g.h);
			for (int y = 0; y < g.h; y++)
				for (int x = 0; x < g.w; x++)
				{
					const uint8_t* row = s->bitmap.buffer + y * s->bitmap.pitch;
					g.bits[y * g.w + x] = s->bitmap.pixel_mode == FT_PIXEL_MODE_MONO ? 255 * ((row[x / 8] >> (7 - x % 8)) & 1) : size ? row[x] : 255 * (row[x] > 127);
				}
		}
		return c[cp] = std::move(g);
	}

	Canvas::Canvas(SDL_Window* w, Fonts& f, bool vsync) : win(w), fonts(f)
	{
		ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | (vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
		if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
		if (!ren) { SDL_Log("renderer: %s", SDL_GetError()); return; }
		SDL_GetRendererOutputSize(ren, &W, &H);
		scale = std::min(W / 640.0, H / 480.0);
		offX = (int)(W - 640 * scale) / 2;
		offY = (int)(H - 480 * scale) / 2;
		unit = std::max(1, (int)std::lround(scale * 2 - 0.1));
		SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
		SDL_RendererInfo info;
		if (!SDL_GetRendererInfo(ren, &info)) SDL_Log("panel %dx%d, %s, unit %d", W, H, info.name, unit);
	}

	Canvas::~Canvas()
	{
		for (auto& t : texts) SDL_DestroyTexture(t.second.t);
		for (auto& t : images) SDL_DestroyTexture(t.second.t);
		if (yuv) SDL_DestroyTexture(yuv);
		if (ren) SDL_DestroyRenderer(ren);
	}

	bool Canvas::loadImage(const std::string& name, const std::string& path)
	{
		FILE* f = fopen(path.c_str(), "rb");
		if (!f) { SDL_Log("image error: %s", path.c_str()); return false; }
		char magic[4];
		uint32_t d[2];
		bool ok = fread(magic, 4, 1, f) == 1 && !memcmp(magic, "BAIM", 4) && fread(d, 8, 1, f) == 1 && d[0] <= 4096 && d[1] <= 4096;
		std::vector<uint8_t> b;
		if (ok) { b.resize((size_t)d[0] * d[1] * 4); ok = fread(b.data(), b.size(), 1, f) == 1; }
		fclose(f);
		if (!ok) { SDL_Log("image error: %s", path.c_str()); return false; }
		SDL_Texture* t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, d[0], d[1]);
		if (!t) return false;
		SDL_UpdateTexture(t, nullptr, b.data(), d[0] * 4);
		SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
		images[name] = {t, (int)d[0], (int)d[1]};
		return true;
	}

	SDL_Rect Canvas::px(Rect r) const
	{
		int x0 = (int)std::lround(r.x * scale), y0 = (int)std::lround(r.y * scale);
		int x1 = (int)std::lround((r.x + r.w) * scale), y1 = (int)std::lround((r.y + r.h) * scale);
		return {offX + x0, offY + y0, x1 - x0, y1 - y0};
	}

	void Canvas::begin(Color bg)
	{
		tick++;
		SDL_RenderSetClipRect(ren, nullptr);
		SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
		SDL_RenderClear(ren);
		fill({0, 0, 640, 480}, bg);
	}

	void Canvas::end()
	{
		SDL_RenderPresent(ren);
		if (texts.size() <= 240) return;
		for (auto it = texts.begin(); it != texts.end();)
		{
			if (tick - it->second.used <= 60) { ++it; continue; }
			SDL_DestroyTexture(it->second.t);
			it = texts.erase(it);
		}
	}

	bool Canvas::capture(const std::string& path)
	{
		SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, W, H, 24, SDL_PIXELFORMAT_BGR24);
		bool ok = s && !SDL_RenderReadPixels(ren, nullptr, SDL_PIXELFORMAT_BGR24, s->pixels, s->pitch) && !SDL_SaveBMP(s, path.c_str());
		SDL_FreeSurface(s);
		return ok;
	}

	void Canvas::clip(const Rect* r)
	{
		SDL_Rect p;
		if (r) p = px(*r);
		SDL_RenderSetClipRect(ren, r ? &p : nullptr);
	}

	void Canvas::fill(Rect r, Color c)
	{
		SDL_Rect p = px(r);
		SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
		SDL_RenderFillRect(ren, &p);
	}

	// 원 한 장의 네 귀퉁이만 확대·축소한다. 자주 그리는 버튼도 별도 텍스처가 필요 없다.
	void Canvas::roundRect(Rect r, Color c, int radius)
	{
		SDL_Rect p = px(r);
		int n = std::min({(int)std::lround(radius * scale), p.w / 2, p.h / 2});
		auto it = images.find("modern");
		if (n <= 0 || it == images.end()) { fill(r, c); return; }
		SDL_Texture* t = it->second.t;
		SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
		SDL_SetTextureColorMod(t, c.r, c.g, c.b);
		SDL_SetTextureAlphaMod(t, c.a);
		for (int i : {0, 1}) for (int j : {0, 1})
		{
			SDL_Rect src{19 * 80 + i * 40, j * 40, 40, 40};
			SDL_Rect dst{p.x + i * (p.w - n), p.y + j * (p.h - n), n, n};
			SDL_RenderCopy(ren, t, &src, &dst);
		}
		SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
		SDL_Rect middle{p.x + n, p.y, p.w - n * 2, p.h};
		if (middle.w > 0) SDL_RenderFillRect(ren, &middle);
		if (p.h > n * 2)
		{
			SDL_Rect edges[] = {{p.x, p.y + n, n, p.h - n * 2}, {p.x + p.w - n, p.y + n, n, p.h - n * 2}};
			SDL_RenderFillRects(ren, edges, 2);
		}
	}

	void Canvas::box(Rect r, Color c)
	{
		if (modern) { roundRect(r, c, 10); return; }
		SDL_Rect p = px(r);
		int u = unit;
		SDL_Rect a[3] = {{p.x + u, p.y, p.w - 2 * u, u}, {p.x, p.y + u, p.w, p.h - 2 * u}, {p.x + u, p.y + p.h - u, p.w - 2 * u, u}};
		SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
		SDL_RenderFillRects(ren, a, 3);
	}

	void Canvas::steps(Rect r, Color c)
	{
		SDL_Rect a[5] = {px({r.x + 8, r.y, r.w - 16, 4}), px({r.x + 4, r.y + 4, r.w - 8, 4}), px({r.x, r.y + 8, r.w, r.h - 16}),
			px({r.x + 4, r.y + r.h - 8, r.w - 8, 4}), px({r.x + 8, r.y + r.h - 4, r.w - 16, 4})};
		SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
		SDL_RenderFillRects(ren, a, 5);
	}

	void Canvas::dashes(Rect r, Color c)
	{
		// 간격이 들쭉날쭉하지 않게 글꼴 한 칸으로 잰다: 두 칸 긋고 한 칸 띄운다
		std::vector<SDL_Rect> a;
		SDL_Rect p = px(r);
		for (int x = p.x; x < p.x + p.w; x += 3 * unit) a.push_back({x, p.y, std::min(2 * unit, p.x + p.w - x), p.h});
		SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
		SDL_RenderFillRects(ren, a.data(), (int)a.size());
	}

	const Fonts::Glyph& Canvas::glyph(Font f, uint32_t cp)
	{
		int size = f == Font::Small ? 17 : f == Font::Title ? 30 : 21;
		return fonts.glyph(f, cp, modern ? (int)std::lround(size * scale) : 0);
	}

	int Canvas::width(const std::string& s, Font f)
	{
		int w = 0;
		f = pick(s, f);
		for (size_t i = 0; i < s.size();) w += glyph(f, nextCodepoint(s, i)).advance;
		return (int)std::ceil(w * unitOf(f) / scale);
	}

	std::string Canvas::fit(const std::string& s, Font f, int maxW)
	{
		f = pick(s, f);
		if (!maxW || width(s, f) <= maxW) return s;
		int dots = width("…", f), w = 0;
		size_t end = 0;
		for (size_t i = 0; i < s.size();)
		{
			size_t before = i;
			w += glyph(f, nextCodepoint(s, i)).advance;
			if (w * unitOf(f) / scale > maxW - dots) { end = before; break; }
			end = i;
		}
		return trim(s.substr(0, end)) + "…";
	}

	std::vector<std::string> Canvas::wrap(const std::string& s, Font f, int maxW, int maxLines)
	{
		std::vector<std::string> out;
		f = pick(s, f);
		size_t start = 0;
		while (start < s.size())
		{
			if ((int)out.size() == maxLines - 1) { out.push_back(fit(s.substr(start), f, maxW)); break; }
			int w = 0;
			size_t i = start, space = 0, end = s.size();
			while (i < s.size())
			{
				size_t before = i;
				uint32_t c = nextCodepoint(s, i);
				w += glyph(f, c).advance;
				if (w * unitOf(f) / scale > maxW) { end = space > start ? space : std::max(before, start + 1); break; }
				if (c == ' ' || isHan(c)) space = i;	// 한자는 글자 사이 어디서나 줄을 바꾼다
			}
			out.push_back(trim(s.substr(start, end - start)));
			start = end;
		}
		return out;
	}

	SDL_Texture* Canvas::textTexture(const std::string& s, Font f, int& w, int& h)
	{
		std::string key = std::string(1, (char)((modern ? 'a' : '0') + (int)f)) + s;
		auto it = texts.find(key);
		if (it != texts.end())
		{
			it->second.used = tick;
			w = it->second.w; h = it->second.h;
			return it->second.t;
		}
		// 위아래로 넉넉한 칸: 한글 윗선에서 6칸 위부터 아래 6칸까지
		int pad = modern ? (int)std::ceil(10 * scale) : 6;
		int above = modern ? glyph(f, 0xAC00).top : fonts.above(f);
		int gh = (modern ? glyph(f, 0xAC00).h : fonts.height(f)) + pad * 2, gw = modern ? 6 : 2;
		for (size_t i = 0; i < s.size();) gw += glyph(f, nextCodepoint(s, i)).advance;
		gw = std::min(gw, 2000);
		std::vector<uint32_t> bits(gw * gh, 0);
		int x = 0;
		for (size_t i = 0; i < s.size();)
		{
			const Fonts::Glyph& g = glyph(f, nextCodepoint(s, i));
			int top = pad + above - g.top;
			for (int gy = 0; gy < g.h; gy++)
				for (int gx = 0; gx < g.w; gx++)
				{
					int X = x + g.left + gx, Y = top + gy;
					if (g.bits[gy * g.w + gx] && X >= 0 && X < gw && Y >= 0 && Y < gh)
						bits[Y * gw + X] = 0x00FFFFFFu | ((uint32_t)g.bits[gy * g.w + gx] << 24);
				}
			x += g.advance;
		}
		SDL_Texture* t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, gw, gh);
		if (!t) return nullptr;
		SDL_UpdateTexture(t, nullptr, bits.data(), gw * 4);
		SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
		SDL_SetTextureScaleMode(t, SDL_ScaleModeNearest);
		texts[key] = {t, gw, gh, tick};
		w = gw; h = gh;
		return t;
	}

	int Canvas::text(const std::string& str, int x, int cy, Font f, Color c, Align a, int maxW)
	{
		if (str.empty()) return 0;
		f = pick(str, f);
		std::string s = fit(str, f, maxW);
		int lw = width(s, f), w, h, u = unitOf(f);
		SDL_Texture* t = textTexture(s, f, w, h);
		if (!t) return 0;
		if (a == Align::Center) x -= lw / 2;
		else if (a == Align::Right) x -= lw;
		SDL_Rect d{offX + (int)std::lround(x * scale), offY + (int)std::lround(cy * scale) - h * u / 2, w * u, h * u};
		SDL_SetTextureColorMod(t, c.r, c.g, c.b);
		SDL_SetTextureAlphaMod(t, c.a);
		SDL_RenderCopy(ren, t, nullptr, &d);
		return lw;
	}

	void Canvas::pixels(const char* const* rows, int cx, int cy, Color c, int k)
	{
		if (modern)
		{
			// design/modern/art.py의 그림 순서. 원래 픽셀 그림과 같은 중심에 둔다.
			static const char* const* const shapes[] = {
				art::play, art::back, art::stop, art::menu, art::down, art::up, art::starOn, art::starOff,
				art::arrowL, art::arrowR, art::check, art::erase, art::moon, art::dot, art::wifi3, art::wifi2,
				art::wifi1, art::battery, art::bolt
			};
			auto it = images.find("modern");
			auto pos = std::find(std::begin(shapes), std::end(shapes), rows);
			if (pos != std::end(shapes) && it != images.end())
			{
				SDL_Texture* t = it->second.t;
				SDL_Rect src{(int)(pos - shapes) * 80, 0, 80, 80};
				SDL_Rect dst = px({cx - 20*k, cy - 20*k, 40*k, 40*k});
				SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
				SDL_SetTextureColorMod(t, c.r, c.g, c.b);
				SDL_SetTextureAlphaMod(t, c.a);
				SDL_RenderCopy(ren, t, &src, &dst);
				return;
			}
		}
		int n = 0, w = 0, u = unit * k;
		while (rows[n]) { w = std::max(w, (int)strlen(rows[n])); n++; }
		int x0 = offX + (int)std::lround(cx * scale) - w * u / 2, y0 = offY + (int)std::lround(cy * scale) - n * u / 2;
		SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
		for (int y = 0; y < n; y++)
			for (int x = 0; rows[y][x];)
			{
				int e = x;
				while (rows[y][e] == '#') e++;
				if (e > x) { SDL_Rect r{x0 + x * u, y0 + y * u, (e - x) * u, u}; SDL_RenderFillRect(ren, &r); x = e; }
				else x++;
			}
	}

	void Canvas::image(const std::string& name, Rect r, bool smooth)
	{
		auto it = images.find(name);
		if (it == images.end()) return;
		SDL_Rect d = px(r);
		SDL_SetTextureScaleMode(it->second.t, smooth ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
		SDL_RenderCopy(ren, it->second.t, nullptr, &d);
	}

	void Canvas::icon(int cx, int cy, int size)
	{
		// 전용 원본 중에서 정수배로 목표 크기에 가장 가깝게 들어가는 것. 같은 크기면 배율이 작은 원본
		int target = (int)std::lround(size * scale), bestPx = 0;
		const Tex* best = nullptr;
		for (int s : {256, 128, 64, 32, 16})
		{
			auto it = images.find("icon" + std::to_string(s));
			int k = target / s;
			if (it != images.end() && k && k * s > bestPx) { bestPx = k * s; best = &it->second; }
		}
		if (!best) return;
		SDL_Rect d{offX + (int)std::lround(cx * scale) - bestPx / 2, offY + (int)std::lround(cy * scale) - bestPx / 2, bestPx, bestPx};
		SDL_SetTextureScaleMode(best->t, SDL_ScaleModeNearest);
		SDL_RenderCopy(ren, best->t, nullptr, &d);
	}

	void Canvas::video(const Picture& p, bool fresh, Rect area)
	{
		if (!yuv || yuvW != p.w || yuvH != p.h)
		{
			if (yuv) SDL_DestroyTexture(yuv);
			SDL_SetYUVConversionMode(SDL_YUV_CONVERSION_AUTOMATIC);
			yuv = SDL_CreateTexture(ren, SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING, p.w, p.h);
			yuvW = p.w; yuvH = p.h;
			if (yuv) SDL_SetTextureScaleMode(yuv, SDL_ScaleModeLinear);
			fresh = true;
		}
		if (!yuv) return;
		SDL_SetYUVConversionMode(p.fullRange ? SDL_YUV_CONVERSION_JPEG : SDL_YUV_CONVERSION_AUTOMATIC);
		if (fresh) SDL_UpdateYUVTexture(yuv, nullptr, p.plane[0], p.pitch[0], p.plane[1], p.pitch[1], p.plane[2], p.pitch[2]);
		SDL_Rect d = px(area);
		SDL_RenderCopy(ren, yuv, nullptr, &d);
	}

	void Canvas::bars(int x, int base, int n, float level, Color on, Color off, bool mirror)
	{
		for (int i = 0; i < n; i++)
		{
			int k = mirror ? n - 1 - i : i, h = 8 + k * 7;
			bool lit = level * n > k;
			Rect r{x + i * 14, base - h, 8, h};
			if (modern) roundRect(r, lit ? on : off, 4);
			else fill(r, lit ? on : off);
		}
	}
}
