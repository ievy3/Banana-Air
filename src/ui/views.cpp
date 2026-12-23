#include "views.h"
#include "art.h"
#include "core/text.h"
#include "third_party/qrcodegen.hpp"
#include <algorithm>
#include <cmath>

namespace ba
{
	namespace
	{
		constexpr Color Bg = rgb(0x12121C), Line = rgb(0x4F5066), Dim = rgb(0x33344A), Teal = rgb(0x22454B), TealHot = rgb(0x2F6670),
			Track = rgb(0x204348), Gold = rgb(0xFEBB27), Key = rgb(0xFBC60C), Yellow = rgb(0xFFDF17), Cream = rgb(0xFAF5DF),
			Mint = rgb(0x53F6CE), Gray = rgb(0x9A978F), Orange = rgb(0xF99514), Pick = rgb(0x3A2B22), Red = rgb(0xD8172C), Black = rgb(0);

		constexpr int NameShown = 3000;		// 채널을 바꾼 뒤 채널명을 보여 주는 시간

		const char* kindName(Kind k) { return tr(k == Kind::TV ? S::TabTv : S::TabRadio); }

		void header(Canvas& c, const SysInfo& s, bool overlay)
		{
			c.fill({0, 0, 640, 48}, overlay ? rgb(0x12121C, 200) : Bg);
			c.icon(30, 24, 40);
			c.text("Banana Air", 60, 24, Font::Body, Cream);
			int x = 628;
			if (s.battery >= 0)
			{
				bool low = s.battery <= 15 && !s.charging;
				Color col = low ? Orange : Cream;
				c.pixels(art::battery, x - 18, 24, col);
				int w = 24 * s.battery / 100;
				c.fill({x - 32, 20, std::max(2, w), 8}, col);
				if (s.charging) c.pixels(art::bolt, x - 48, 24, Key);
				x -= s.charging ? 64 : 46;
			}
			char t[8];
			snprintf(t, sizeof t, "%02d:%02d", s.hour, s.minute);
			x -= c.text(t, x, 24, Font::Body, Cream, Align::Right) + 14;
			if (s.wifi >= 0)
			{
				c.pixels(art::wifi3, x - 13, 17, s.wifi >= 3 ? Cream : Dim);
				c.pixels(art::wifi2, x - 13, 24, s.wifi >= 2 ? Cream : Dim);
				c.pixels(art::wifi1, x - 13, 31, s.wifi >= 1 ? Cream : Dim);
			}
		}

		std::string dots(int64_t now) { return std::string((now / 400) % 4, '.'); }

		void footer(Canvas& c, const App& a, bool overlay)
		{
			const Playback& p = a.playback();
			c.fill({0, 434, 640, 46}, overlay ? rgb(0x12121C, 200) : Black);
			c.pixels(art::play, 28, 457, Mint);
			int w = c.text(p.channel().label(), 48, 457, Font::Body, Mint, Align::Left, 360);
			std::string sub = p.title().empty() ? p.channel().groupLabel() : p.title();
			int x = 48 + w + 18;
			if (x > 560) return;
			c.fill({x, 447, 2, 20}, Line);
			c.text(sub, x + 18, 457, Font::Small, Cream, Align::Left, 616 - x - 18);
		}

		void keyBadge(Canvas& c, const std::string& k, int x, int cy)
		{
			c.box({x, cy - 13, 26, 26}, Gold);
			c.text(k, x + 13, cy, Font::Small, Bg, Align::Center);
		}

		// 방송 그림이 없을 때 위 화면 가운데의 안내. key가 있으면 hint 앞에 버튼을 그린다
		void card(Canvas& c, const Channel& ch, const std::string& status, Color col, const std::string& hint, const char* key = nullptr)
		{
			c.icon(320, 160, 128);
			std::string name = ch.label();
			Font f = c.pick(name, Font::Title);
			auto lines = c.wrap(name, f, 560, 2);
			int y = lines.size() > 1 ? 254 : 268;
			for (auto& l : lines) { c.text(l, 320, y, f, Cream, Align::Center); y += 38; }
			c.text(std::string(kindName(ch.kind)) + "  ·  " + ch.groupLabel(), 320, y, Font::Small, Gray, Align::Center, 560);
			if (!status.empty()) c.text(status, 320, y + 50, Font::Body, col, Align::Center, 600);
			if (hint.empty()) return;
			if (key) keyBadge(c, key, 320 - (c.width(hint, Font::Small) + 34) / 2, y + 86);
			c.text(hint, key ? 337 : 320, y + (key ? 86 : 84), Font::Small, Gray, Align::Center, 560);
		}
	}

	bool topAnimates(const App& a, int64_t now)
	{
		const Playback& p = a.playback();
		if (a.panelsOff() == PanelsOff::Both) return false;
		if (p.state() == PlayState::Connecting || p.state() == PlayState::Waiting) return true;
		if (p.state() != PlayState::Playing) return false;
		if (p.channel().kind == Kind::Radio) return a.state().waves;
		return now - a.startedAt() < NameShown + 200;
	}

	void drawTop(Canvas& c, const App& a, const IScreenPlayer& player, bool fresh, const SysInfo& sys, int64_t now)
	{
		const Playback& p = a.playback();
		if (a.panelsOff() == PanelsOff::Both) { c.begin(Black); return; }
		const Picture* pic = player.picture();
		if (p.state() == PlayState::Playing && p.channel().kind == Kind::TV && pic)
		{
			c.begin(Black);
			int w = 640, h = (int)std::lround(640 / pic->aspect);
			if (h > 480) { h = 480; w = (int)std::lround(480 * pic->aspect); }
			if (std::abs(h - 480) < 6) h = 480;		// 4:3에 가까우면 화면을 채운다
			Rect r{(640 - w) / 2, (480 - h) / 2, w, h};
			c.video(*pic, fresh, r);
			// 위아래 빈 띠에는 시안처럼 머리글과 채널명을 두고, 그림을 가리는 표시는 전환 뒤 3초만 둔다
			bool letterbox = r.y >= 48, brief = now - a.startedAt() < NameShown;
			if (letterbox || brief)
			{
				header(c, sys, !letterbox);
				footer(c, a, !letterbox);
			}
			if (brief)
			{
				int y = std::max(r.y, 48) + 12;
				c.box({16, y, 104, 34}, Red);
				c.pixels(art::dot, 36, y + 17, Cream);
				c.text("LIVE", 52, y + 17, Font::Body, Cream);
			}
			return;
		}

		c.begin(Bg);
		header(c, sys, false);
		if (a.emptyLibrary() && !p.hasChannel())
		{
			c.icon(320, 196, 128);
			c.text("Banana Air", 320, 300, Font::Title, Cream, Align::Center);
			c.text(tr(S::Welcome), 320, 346, Font::Body, Gray, Align::Center, 600);
			return;
		}
		if (p.state() == PlayState::Playing && p.channel().kind == Kind::Radio)
		{
			c.image("night", {0, 48, 640, 321}, true);
			c.text(p.channel().label(), 320, p.title().empty() ? 412 : 404, Font::Title, Cream, Align::Center, 420);
			c.text(p.title().empty() ? p.channel().groupLabel() : p.title(), 320, 444, Font::Body, p.title().empty() ? Gray : Mint, Align::Center, 420);
			float level = a.state().waves ? player.level() : 1;
			c.bars(24, 440, 5, level, Mint, Dim, false);
			c.bars(552, 440, 5, level, Mint, Dim, true);
			return;
		}
		switch (p.state())
		{
		case PlayState::Connecting: card(c, p.channel(), a.status() + dots(now), Mint, ""); return;
		case PlayState::Waiting: card(c, p.channel(), tr(errText(p.error())), Orange, a.status() + dots(now)); return;
		case PlayState::Failed: card(c, p.channel(), tr(errText(p.error())), Orange, tr(errHint(p.error()))); return;
		default: break;
		}
		// 재생 전: 목록에서는 고른 채널, 재생 화면에서는 마지막 방송
		if (a.screen() == Screen::Player && p.hasChannel()) card(c, p.channel(), tr(S::Stopped), Gray, a.primaryLabel(), "A");
		else if (!a.rows().empty()) card(c, a.channels()[a.rows()[a.cursor()]], "", Gray, "");
		else { c.icon(320, 200, 128); c.text("Banana Air", 320, 304, Font::Title, Cream, Align::Center); }
	}

	namespace
	{
		void toastLine(Canvas& c, const App& a, Rect r)
		{
			c.box(r, TealHot);
			c.text(a.toast(), r.x + r.w / 2, r.y + r.h / 2, Font::Small, Cream, Align::Center, r.w - 20);
		}

		void drawList(Canvas& c, const App& a, int64_t now)
		{
			for (int i = 0; i < 2; i++)
			{
				Rect k = lay::tabKey(i);
				c.frame(k, a.pressed() == App::HTab + 10 + i ? Yellow : Gray);
				c.text(i ? "R" : "L", k.x + k.w / 2, k.y + k.h / 2, Font::Body, Cream, Align::Center);
			}
			for (int i = 0; i < TabCount; i++)
			{
				Rect t = lay::tab(i);
				bool on = (int)a.tab() == i;
				if (on || a.pressed() == App::HTab + i) c.box({t.x + 6, t.y + 4, t.w - 12, t.h - 8}, on ? Gold : Dim);
				c.text(tr(tabName(i)), t.x + t.w / 2, t.y + t.h / 2, Font::Body, on ? Bg : Cream, Align::Center);
			}
			c.fill({16, 53, 608, 2}, Line);

			const Playback& p = a.playback();
			int cy = lay::nowBar.y + lay::nowBar.h / 2;
			if (p.hasChannel())
			{
				bool playing = p.state() == PlayState::Playing, failed = p.state() == PlayState::Failed;
				Color col = playing ? Mint : failed ? Orange : Gray;
				if (playing) c.pixels(art::play, 36, cy, Mint);
				else if (failed) c.text("!", 36, cy, Font::Body, Orange, Align::Center);
				else if (p.active()) c.pixels(art::dot, 36, cy, (now / 400) % 2 ? Mint : Dim);
				else c.pixels(art::stop, 36, cy, Gray);
				std::string s = playing ? "" : tr(p.active() ? S::Connecting : failed ? S::FailedShort : S::Stopped);
				int sw = s.empty() ? 0 : c.width(s, Font::Small) + 14;
				int w = c.text(p.channel().label(), 58, cy, Font::Body, col, Align::Left, 370 - sw);
				if (sw) c.text(s, 58 + w + 14, cy, Font::Small, Gray);
			}
			else c.text(tr(S::NothingPlaying), 28, cy, Font::Small, Gray);
			if (a.pressed() == App::HGroup) c.box({446, 62, 178, 44}, Dim);
			c.pixels(art::down, 606, cy, Cream);
			c.text(a.groupName(), 588, cy, Font::Body, Cream, Align::Right, 136);
			c.fill({16, 110, 608, 2}, Line);

			auto& rows = a.rows();
			if (rows.empty())
			{
				static const S why[TabCount][2] = {{S::NoTv, S::NoTvHint}, {S::NoRadio, S::NoRadioHint}, {S::NoFavorites, S::NoFavoritesHint}, {S::NoRecent, S::NoRecentHint}};
				c.text(tr(why[(int)a.tab()][0]), 320, 236, Font::Body, Cream, Align::Center);
				c.text(tr(why[(int)a.tab()][1]), 320, 274, Font::Small, Gray, Align::Center);
			}
			c.clip(&lay::list);
			bool mixed = a.tab() == Tab::Favorites || a.tab() == Tab::Recent;
			int first = (int)(a.scroll() / lay::RowH);
			for (int i = first; i < (int)rows.size() && i <= first + lay::Rows; i++)
			{
				const Channel& ch = a.channels()[rows[i]];
				int y = lay::ListY + i * lay::RowH - (int)std::lround(a.scroll()), m = y + lay::RowH / 2;
				bool now_ = a.isCurrent(ch) && p.state() == PlayState::Playing, cur = i == a.cursor();
				if (cur) c.fill({14, y + 3, 612, lay::RowH - 6}, Pick);
				else if (a.pressed() == App::HRow + i) c.fill({14, y + 3, 612, lay::RowH - 6}, Dim);
				if (i + 1 < (int)rows.size()) c.fill({20, y + lay::RowH - 1, 600, 1}, Dim);
				if (now_) c.pixels(art::play, 36, m, Mint);
				Color col = now_ ? Mint : Cream;
				c.text(twoDigits(i + 1), 86, m, Font::Body, now_ ? Mint : Gray, Align::Center);
				c.text(ch.label(), 122, m, Font::Body, col, Align::Left, mixed ? 360 : 430);
				if (mixed) c.text(kindName(ch.kind), 556, m, Font::Small, Gray, Align::Right);
				bool fav = a.favorite(ch.id);
				c.pixels(fav ? art::starOn : art::starOff, 592, m, fav ? Yellow : Gray);
				if (cur) c.frame({12, y + 1, 616, lay::RowH - 2}, Yellow, 3);
			}
			c.clip(nullptr);
			if ((int)rows.size() > lay::Rows)
			{
				int total = (int)rows.size() * lay::RowH, h = std::max(16, lay::list.h * lay::list.h / total);
				int y = lay::ListY + (int)((lay::list.h - h) * a.scroll() / (total - lay::list.h));
				c.fill({632, lay::ListY, 4, lay::list.h}, Dim);
				c.fill({632, y, 4, h}, Gold);
			}

			Rect all{16, 402, 608, 42};
			c.box(all, Teal);
			bool step = a.canStep(), has = p.hasChannel();
			for (int i = 0; i < 4; i++)
			{
				Rect r = lay::control(i);
				if (a.pressed() == App::HControl + i) c.box(r, TealHot);
				if (i) c.fill({r.x - 1, r.y + 8, 2, r.h - 16}, Line);
				int x = r.x + r.w / 2, y = r.y + r.h / 2;
				Color col = i == 3 || (i == 1 ? has : step) ? Cream : rgb(0x6F8488);
				std::string label = i == 1 && has ? a.primaryLabel() : tr(i == 0 ? S::Prev : i == 1 ? S::Stop : i == 2 ? S::Next : S::Menu);
				int w = c.width(label, Font::Small) + 22;
				if (i == 2)
				{
					c.text(label, x - w / 2, y, Font::Small, col);
					c.pixels(art::play, x + w / 2 - 7, y, col);
					continue;
				}
				bool isPlay = i == 1 && has && !p.active();
				c.pixels(i == 0 ? art::back : i == 3 ? art::menu : isPlay ? art::play : art::stop, x - w / 2 + 6, y, col);
				c.text(label, x - w / 2 + 22, y, Font::Small, col);
			}
			if (!a.toast().empty()) { toastLine(c, a, {16, 447, 608, 31}); return; }
			static const struct { const char* key; S what; } hints[4] = {{"A", S::Play}, {"B", S::Exit}, {"X", S::Favorite}, {"Y", S::Group}};
			int x = 20;
			for (auto& h : hints)
			{
				keyBadge(c, h.key, x, 463);
				x += 34;
				x += c.text(tr(h.what), x, 463, Font::Small, Cream) + 20;
			}
			int w = c.text(tr(S::PlayerScreen), 628, 463, Font::Small, Cream, Align::Right);
			c.text("SELECT", 628 - w - 8, 463, Font::Small, Key, Align::Right);
		}

		void drawPlayer(Canvas& c, const App& a, int64_t now)
		{
			const Playback& p = a.playback();
			const Channel& ch = p.channel();
			c.text(ch.label(), 28, 38, Font::Title, Cream, Align::Left, 500);
			if (a.favorite(ch.id)) c.pixels(art::starOn, 598, 38, Yellow);
			Color col = p.state() == PlayState::Failed || p.state() == PlayState::Waiting ? Orange : p.state() == PlayState::Stopped ? Gray : Key;
			bool blink = p.state() == PlayState::Connecting && (now / 400) % 2;
			c.pixels(art::dot, 36, 82, blink ? Dim : col);
			c.text(a.status(), 56, 82, Font::Body, col, Align::Left, 440);
			int at = a.orderIndex(), n = a.orderCount();
			if (n) c.text((at < 0 ? std::string("--") : twoDigits(at + 1)) + " / " + twoDigits(n), 612, 82, Font::Small, Gray, Align::Right);

			c.text(tr(S::Volume), 28, 124, Font::Small, Cream);
			int v = a.state().volume;
			c.text(std::to_string(v) + "%", 612, 124, Font::Small, Gray, Align::Right);
			Rect b = lay::volume;
			c.fill(b, Track);
			c.fill({b.x, b.y, b.w * v / 100, b.h}, Gold);
			int kx = std::min(b.x + b.w - 8, std::max(b.x, b.x + b.w * v / 100 - 4));
			c.fill({kx, b.y - 5, 8, b.h + 10}, Cream);

			const char* label[10] = {tr(S::Prev), tr(S::VolDown), a.primaryLabel(), tr(S::VolUp), tr(S::Next), tr(S::List), tr(S::Favorite), tr(S::Group), tr(S::Back), tr(S::Menu)};
			static const char* key[10] = {"L", nullptr, "A", nullptr, "R", "SELECT", "X", "Y", "B", "START"};
			bool step = a.canStep();
			for (int i = 0; i < 10; i++)
			{
				Rect r = lay::key(i);
				bool dead = (i == 0 || i == 4) && !step;
				c.fill(r, a.pressed() == App::HKey + i ? TealHot : Teal);
				int x = r.x + r.w / 2;
				c.text(label[i], x, r.y + 24, Font::Body, dead ? rgb(0x6F8488) : Cream, Align::Center, r.w - 4);
				Color kc = dead ? rgb(0x7C7440) : Key;
				if (key[i]) c.text(key[i], x, r.y + 54, Font::Body, kc, Align::Center);
				else c.pixels(i == 1 ? art::arrowL : art::arrowR, x, r.y + 54, kc);
			}

			if (!a.toast().empty()) toastLine(c, a, {20, 366, 600, 40});
			else if (p.state() == PlayState::Failed) c.text(tr(errHint(p.error())), 28, 386, Font::Small, Gray, Align::Left, 584);
			else if (!p.title().empty())
			{
				int w = c.text(tr(ch.kind == Kind::TV ? S::NowTv : S::NowRadio), 28, 386, Font::Small, Cream);
				c.text(p.title(), 28 + w + 26, 386, Font::Body, Cream, Align::Left, 584 - w - 26);
			}
			else
			{
				int w = c.text(tr(S::Group), 28, 386, Font::Small, Gray);
				c.text(ch.groupLabel(), 28 + w + 26, 386, Font::Small, Cream, Align::Left, 584 - w - 26);
			}
			static const S foot[3] = {S::Info, S::ScreenOff, S::Exit};
			for (int i = 0; i < 3; i++)
			{
				Rect r = lay::foot(i);
				c.fill(r, a.pressed() == App::HFoot + i ? TealHot : Teal);
				c.text(tr(foot[i]), r.x + r.w / 2, r.y + r.h / 2, Font::Small, Cream, Align::Center);
			}
		}

		void drawEmpty(Canvas& c, const App& a)
		{
			c.text(tr(S::EmptyTitle), 320, 48, Font::Title, Cream, Align::Center);
			c.text(tr(S::EmptyHint), 320, 100, Font::Small, Cream, Align::Center);
			c.box({40, 128, 560, 176}, rgb(0x1B1C2A));
			c.text(tr(S::EmptyWhere), 64, 156, Font::Small, Gray);
			std::string dir = a.folder();
			// 기기의 /data는 카드의 최상위 폴더다
			bool card = startsWith(dir, "/data/");
			std::string where = card ? std::string(tr(S::SdCard)) + " / " + dir.substr(6) : dir;
			Font f = c.pick(where, Font::Body);
			int y = 190;
			for (auto& l : c.wrap(where, f, 512, 2)) { c.text(l, 64, y, f, Key); y += 28; }
			c.text("tv.m3u", 64, 250, Font::Body, Mint);
			c.text(tr(S::EmptyTvFile), 220, 250, Font::Small, Cream);
			c.text("radio.m3u", 64, 280, Font::Body, Mint);
			c.text(tr(S::EmptyRadioFile), 220, 280, Font::Small, Cream);
			static const struct { const char* key; S what; } act[4] = {{"A", S::TitlePhone}, {"X", S::Reload}, {"B", S::Exit}, {"START", S::Menu}};
			for (int i = 0; i < 4; i++)
			{
				Rect r = lay::empty(i);
				c.box(r, a.pressed() == App::HEmpty + i ? TealHot : Teal);
				int k = c.width(act[i].key, Font::Body) + 16, x = r.x + (r.w - k - c.width(tr(act[i].what), Font::Body)) / 2;
				c.text(act[i].key, x, r.y + r.h / 2, Font::Body, Key);
				c.text(tr(act[i].what), x + k, r.y + r.h / 2, Font::Body, Cream);
			}
			if (!a.toast().empty()) toastLine(c, a, {40, 446, 560, 30});
		}

		// QR 코드. 한 칸은 패널 픽셀의 정수배이고 둘레에 네 칸을 비운다
		void drawQr(Canvas& c, const std::string& text, Rect box)
		{
			static std::string made;
			static std::vector<std::string> rows;
			if (made != text)
			{
				made = text;
				auto qr = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
				rows.assign(qr.getSize(), "");
				for (int y = 0; y < qr.getSize(); y++) for (int x = 0; x < qr.getSize(); x++) rows[y] += qr.getModule(x, y) ? '#' : '.';
			}
			std::vector<const char*> p;
			for (auto& r : rows) p.push_back(r.c_str());
			p.push_back(nullptr);
			c.fill(box, rgb(0xFFFFFF));
			c.pixels(p.data(), box.x + box.w / 2, box.y + box.h / 2, Black, rows.size() <= 29 ? 4 : 3);
		}

		void drawPhone(Canvas& c, const App& a)
		{
			if (a.phone().empty())
			{
				c.text(tr(S::PhoneNoWifi), 320, 220, Font::Body, Cream, Align::Center);
				c.text(tr(S::PhoneNoWifiHint), 320, 260, Font::Small, Gray, Align::Center);
				if (!a.toast().empty()) toastLine(c, a, {24, 440, 592, 34});
				return;
			}
			drawQr(c, a.phone(), lay::qr);
			static const S steps[3] = {S::PhoneStep1, S::PhoneStep2, S::PhoneStep3};
			int y = lay::qrText.y + 14;
			for (int i = 0; i < 3; i++)
			{
				keyBadge(c, std::to_string(i + 1), lay::qrText.x, y);
				Font f = c.pick(tr(steps[i]), Font::Small);
				for (auto& l : c.wrap(tr(steps[i]), f, lay::qrText.w - 38, 3)) { c.text(l, lay::qrText.x + 38, y, f, Cream); y += 26; }
				y += 20;
			}
			c.text(tr(S::PhoneOr), 28, 396, Font::Small, Gray);
			c.text(a.phone().substr(7), 28, 422, Font::Body, Key, Align::Left, 584);	// http://는 적지 않아도 열린다
			if (!a.toast().empty()) toastLine(c, a, {24, 442, 592, 32});
			else c.text(tr(S::PhoneNote), 28, 458, Font::Small, Gray, Align::Left, 584);
		}

		void drawModal(Canvas& c, const App& a)
		{
			Modal m = a.modal();
			if (m == Modal::Exit || m == Modal::Delete)
			{
				c.fill({0, 0, 640, 480}, rgb(0x08080E, 190));
				c.box({70, 130, 500, 220}, rgb(0x1B1C2A));
				c.frame({70, 130, 500, 220}, Line, 3);
				bool del = m == Modal::Delete;
				c.text(tr(del ? S::DeleteAsk : S::ExitAsk), 320, del ? 172 : 190, Font::Body, Cream, Align::Center);
				if (del && a.detail()) c.text(a.detail()->label(), 320, 216, Font::Body, Key, Align::Center, 460);
				const S b[2] = {S::Cancel, del ? S::Delete : S::Exit};
				for (int i = 0; i < 2; i++)
				{
					Rect r = lay::confirm(i);
					bool on = a.modalCursor() == i;
					c.box(r, on ? Pick : Teal);
					if (on) c.frame(r, Yellow, 3);
					c.text(tr(b[i]), r.x + r.w / 2, r.y + r.h / 2, Font::Body, Cream, Align::Center);
				}
				return;
			}
			static const S titles[] = {S::None, S::Menu, S::TitleGroups, S::TitleDetail, S::TitleSettings, S::TitleReport, S::None, S::TitlePhone, S::None};
			c.fill({0, 0, 640, 480}, Bg);
			c.text(tr(titles[(int)m]), 28, 37, Font::Title, Cream);
			Rect x = lay::modalClose();
			c.box(x, a.pressed() == App::HModalClose ? TealHot : Teal);
			c.text("B", x.x + 20, x.y + x.h / 2, Font::Small, Key, Align::Center);
			c.text(tr(S::Close), x.x + 36, x.y + x.h / 2, Font::Small, Cream);
			c.fill({16, 72, 608, 2}, Line);

			if (m == Modal::Detail)
			{
				const Channel* d = a.detail();
				if (!d) return;
				int y = 108;
				std::string name = d->label();
				Font f = c.pick(name, Font::Title);
				for (auto& l : c.wrap(name, f, 584, 5)) { c.text(l, 28, y, f, Cream); y += 38; }
				y += 10;
				std::string rows[3][2] = {{tr(S::Kind), kindName(d->kind)}, {tr(S::Group), d->groupLabel()}, {tr(S::ListFile), d->file + (d->line ? "  " + tr(S::LineNo, d->line) : "")}};
				for (auto& r : rows)
				{
					c.text(r[0], 28, y, Font::Small, Gray);
					c.text(r[1], 160, y, Font::Body, Cream, Align::Left, 452);
					y += 40;
				}
				if (!a.isAdded(*d)) return;
				Rect r = lay::deleteRow;
				c.box(r, a.pressed() == App::HDelete ? TealHot : Teal);
				int w = 38 + c.width(tr(S::DeleteThis), Font::Body), x0 = r.x + (r.w - w) / 2;
				keyBadge(c, "X", x0, r.y + r.h / 2);
				c.text(tr(S::DeleteThis), x0 + 38, r.y + r.h / 2, Font::Body, Cream);
				return;
			}
			if (m == Modal::Phone) { drawPhone(c, a); return; }
			auto items = a.modalItems();
			auto groups = m == Modal::Groups ? a.groups() : std::vector<Group>();
			for (int i = 0; i < lay::ModalRows && a.modalTop() + i < (int)items.size(); i++)
			{
				int k = a.modalTop() + i;
				Rect r = lay::modalRow(i);
				int cy = r.y + r.h / 2;
				bool on = k == a.modalCursor() && m != Modal::Report;
				if (on) c.fill({r.x + 2, r.y + 3, r.w - 4, r.h - 6}, Pick);
				else if (a.pressed() == App::HModal + k && m != Modal::Report) c.fill({r.x + 2, r.y + 3, r.w - 4, r.h - 6}, Dim);
				c.fill({r.x + 4, r.y + r.h - 1, r.w - 8, 1}, Dim);
				size_t tab = items[k].find('\t');
				std::string left = items[k].substr(0, tab), right = tab == std::string::npos ? "" : items[k].substr(tab + 1);
				if (m == Modal::Report)
				{
					c.text(left, r.x + 8, cy, Font::Small, Key, Align::Left, 214);
					c.text(right, r.x + 230, cy, Font::Small, Cream, Align::Left, 356);
				}
				else
				{
					bool chosen = m == Modal::Groups && (k ? !a.group().empty() && items[k] == a.groupName() : a.group().empty());
					c.text(left, r.x + 20, cy, Font::Body, chosen ? Mint : Cream, Align::Left, 440);
					if (m == Modal::Groups) c.text(std::to_string(groups[k].count), r.x + r.w - 20, cy, Font::Small, Gray, Align::Right);
					if (m == Modal::Settings)
					{
						int w = c.text(right, r.x + r.w - 40, cy, Font::Body, Key, Align::Right);
						c.pixels(art::play, r.x + r.w - 20, cy, on ? Cream : Dim);
						c.pixels(art::back, r.x + r.w - 40 - w - 20, cy, on ? Cream : Dim);
					}
				}
				if (on) c.frame({r.x, r.y + 1, r.w, r.h - 2}, Yellow, 3);
			}
			if (a.modalTop() > 0) c.pixels(art::up, 320, 78, Key);
			if (a.modalTop() + lay::ModalRows < (int)items.size()) c.pixels(art::down, 320, 430, Key);
			std::string note;
			if (!a.toast().empty()) { toastLine(c, a, {24, 440, 592, 34}); return; }
			if (m == Modal::Report) note = tr(S::ReportNote, (int)a.issues().size());
			else if (m == Modal::Settings) note = tr(S::SetNote);
			else if (m == Modal::Menu && !a.writable()) note = tr(S::NotWritable);
			if (!note.empty()) c.text(note, 28, 456, Font::Small, Gray, Align::Left, 584);
		}
	}

	void drawBottom(Canvas& c, const App& a, int64_t now)
	{
		if (a.panelsOff() != PanelsOff::None) { c.begin(Black); return; }
		c.begin(Bg);
		if (a.screen() == Screen::Player && a.playback().hasChannel()) drawPlayer(c, a, now);
		else if (a.emptyLibrary()) drawEmpty(c, a);
		else drawList(c, a, now);
		if (a.modal() != Modal::None) drawModal(c, a);
	}
}
