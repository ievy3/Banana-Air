#include "views.h"
#include "core/countries.h"
#include "core/credits.h"
#include "core/text.h"
#include "theme.h"
#include "third_party/qrcodegen.hpp"
#include <algorithm>
#include <cmath>

namespace ba
{
	namespace
	{
		constexpr Color Black = rgb(0);
		constexpr int NameShown = 3000;		// 채널을 바꾼 뒤 채널명을 보여 주는 시간
		constexpr int TitleX = 26, OrderX = 614;	// 재생 화면의 머리에서 글의 양 끝
		constexpr int RowX = 24;			// 창의 행에서 글이 시작하는 자리(행의 왼쪽 끝에서)

		const char* kindName(Kind k) { return tr(k == Kind::TV ? S::TabTv : S::TabRadio); }

		// 실패를 알리는 느낌표
		void alertMark(Canvas& c, const Theme& t, Rect r)
		{
			c.box(r, t.Orange);
			c.text("!", r.x + r.w / 2, r.y + r.h / 2, Font::Body, t.Ink, Align::Center);
		}

		// sleep: 취침 타이머가 끝날 때까지 남은 분
		void header(Canvas& c, const Theme& t, const SysInfo& s, bool overlay, int sleep)
		{
			t.topBar(c, overlay);
			c.icon(30, 24, 40);
			c.text("Banana Air", 56, 24, Font::Body, t.Cream);
			int x = 624;
			if (s.battery >= 0)
			{
				bool low = s.battery <= 15 && !s.charging;
				Color col = low ? t.Orange : t.Cream;
				c.pixels(art::battery, x - 18, 24, col);
				int w = 24 * s.battery / 100;
				c.fill({x - 32, 20, std::max(2, w), 8}, col);
				if (s.charging) c.pixels(art::bolt, x - 48, 24, t.Key);
				else if (low) c.text("!", x - 48, 24, Font::Body, col, Align::Center);
				x -= s.charging || low ? 64 : 46;
			}
			char b[8];
			snprintf(b, sizeof b, "%02d:%02d", s.hour, s.minute);
			x -= c.text(b, x, 24, Font::Body, t.clock, Align::Right) + 14;
			if (s.wifi >= 0)
			{
				c.pixels(art::wifi3, x - 13, 17, s.wifi >= 3 ? t.Cream : t.Line);
				c.pixels(art::wifi2, x - 13, 24, s.wifi >= 2 ? t.Cream : t.Line);
				c.pixels(art::wifi1, x - 13, 31, s.wifi >= 1 ? t.Cream : t.Line);
				x -= 42;
			}
			if (!sleep) return;
			x -= c.text(tr(S::Minutes, sleep), x, 24, Font::Small, t.Cream, Align::Right);
			c.pixels(art::moon, x - 15, 24, t.Key);
		}

		std::string dots(int64_t now) { return std::string((now / 400) % 4, '.'); }

		void footer(Canvas& c, const Theme& t, const App& a, bool overlay)
		{
			const Playback& p = a.playback();
			t.bottomBar(c, overlay);
			c.pixels(art::play, 28, 456, t.Mint);
			int w = c.text(p.channel().label(), 50, 456, Font::Body, t.Cream, Align::Left, 360);
			std::string sub = p.title().empty() ? p.channel().groupLabel() : p.title();
			int x = 50 + w + 26;
			c.text(sub, x, 456, Font::Small, t.Gray, Align::Left, 616 - x);
		}

		void keyBadge(Canvas& c, const Theme& t, const std::string& k, int x, int cy)
		{
			c.text(k, x + 13, cy, Font::Small, t.Cream, Align::Center);
		}

		// 단축키와 하는 일을 한 줄로 가운데에 놓는다. 단축키만 색을 달리한다
		void keyed(Canvas& c, const std::string& key, const std::string& what, int cx, int cy, Font f, Color keyCol, Color col)
		{
			int w = c.width(key, f), x = cx - (w + c.width(what, f)) / 2;
			c.text(key, x, cy, f, keyCol);
			c.text(what, x + w, cy, f, col);
		}

		// 방송 그림이 없을 때 위 화면 가운데의 안내. key가 있으면 hint 앞에 버튼을 그린다
		// 연결하지 못했을 때 할 일. 목록의 주소여서 앱이 그 목록을 받는 동안에는 받은 양
		std::string failHint(const App& a)
		{
			return a.importingCurrent() ? tr(S::ListGetting, a.progress()) : tr(errHint(a.playback().error()));
		}

		void card(Canvas& c, const Theme& t, const Channel& ch, const std::string& status, Color col, bool failed, const std::string& hint, const char* key = nullptr)
		{
			c.icon(320, 156, 128);
			std::string name = ch.label();
			Font f = c.pick(name, Font::Title);
			auto lines = c.wrap(name, f, 560, 2);
			int y = lines.size() > 1 ? 258 : 262;
			for (auto& l : lines) { c.text(l, 320, y, f, t.Cream, Align::Center); y += 38; }
			c.text(std::string(kindName(ch.kind)) + "  ·  " + ch.groupLabel(), 320, y, Font::Small, t.Gray, Align::Center, 560);
			y += 56;
			if (failed)
			{
				std::string s = c.fit(status, Font::Body, 540);
				int x = 320 - (38 + c.width(s, Font::Body)) / 2;
				alertMark(c, t, {x, y - 14, 26, 28});
				c.text(s, x + 38, y, Font::Body, col);
			}
			else c.text(status, 320, y, Font::Body, col, Align::Center, 600);
			if (hint.empty()) return;
			y += 40;
			if (key) keyBadge(c, t, key, 320 - (c.width(hint, Font::Small) + 34) / 2, y);
			c.text(hint, key ? 337 : 320, y, Font::Small, t.Gray, Align::Center, 560);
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

	static void topScreen(Canvas& c, const App& a, const IScreenPlayer& player, bool fresh, const SysInfo& sys, int64_t now)
	{
		const Theme& t = theme(a.state().theme);
		c.setModern(t.modern);
		const Playback& p = a.playback();
		if (a.panelsOff() == PanelsOff::Both) { c.begin(Black); return; }
		const Picture* pic = player.picture();
		if (p.state() == PlayState::Playing && p.channel().kind == Kind::TV && pic)
		{
			int w = 640, h = (int)std::lround(640 / pic->aspect);
			if (h > 480) { h = 480; w = (int)std::lround(480 * pic->aspect); }
			if (std::abs(h - 480) < 6) h = 480;		// 4:3에 가까우면 화면을 채운다
			bool cover = a.state().fill && w == 640 && h < 480;
			Rect r = cover ? Rect{0, 0, 640, 480} : Rect{(640 - w) / 2, (480 - h) / 2, w, h};
			bool letterbox = r.y >= 48;
			c.begin(letterbox ? t.Bg : Black);
			c.video(*pic, fresh, r, cover);
			// 위아래 빈 띠에는 시안처럼 머리글과 채널명을 두고, 그림을 가리는 표시는 전환 뒤 3초만 둔다
			bool brief = now - a.startedAt() < NameShown;
			if (letterbox || brief)
			{
				header(c, t, sys, !letterbox, a.sleepLeft());
				footer(c, t, a, !letterbox);
			}
			if (brief)
			{
				int y = std::max(r.y, 48) + 12;
				c.box({16, y, 104, 34}, t.Red);
				c.pixels(art::dot, 36, y + 17, t.Cream);
				c.text("LIVE", 52, y + 17, Font::Body, t.Cream);
			}
			return;
		}

		if (p.state() == PlayState::Playing && p.channel().kind == Kind::Radio && a.state().visualFull && c.hasLive())
		{
			c.begin(Black);
			c.live({0, 0, 640, 480});
			if (now - a.startedAt() < NameShown)
			{
				header(c, t, sys, true, a.sleepLeft());
				footer(c, t, a, true);
			}
			return;
		}

		c.begin(t.Bg);
		header(c, t, sys, false, a.sleepLeft());
		if (a.emptyLibrary() && !p.hasChannel())
		{
			c.icon(320, 190, 128);
			c.text("Banana Air", 320, 300, Font::Title, t.Cream, Align::Center);
			c.text(tr(S::Welcome), 320, 348, Font::Body, t.Gray, Align::Center, 600);
			return;
		}
		if (p.state() == PlayState::Playing && p.channel().kind == Kind::Radio)
		{
			if (!c.live({0, 48, 640, 320})) c.image(std::string("radio-") + themeKey(a.state().theme), {0, 48, 640, 320});
			c.fill({0, 368, 640, 112}, t.radioBg);
			bool song = !p.title().empty();
			c.text(p.channel().label(), 320, 404, Font::Title, t.Cream, Align::Center, 420);
			c.text(song ? p.title() : p.channel().groupLabel(), 320, 444, Font::Body, song ? t.song : t.Gray, Align::Center, 420);
			float level = a.state().waves ? player.level() : 1;
			c.bars(24, 440, 5, level, t.Mint, t.barOff, false);
			c.bars(552, 440, 5, level, t.Mint, t.barOff, true);
			return;
		}
		switch (p.state())
		{
		case PlayState::Connecting: card(c, t, p.channel(), a.status() + dots(now), t.Mint, false, ""); return;
		case PlayState::Waiting: card(c, t, p.channel(), tr(errText(p.error())), t.Orange, true, a.status() + dots(now)); return;
		case PlayState::Failed: card(c, t, p.channel(), tr(errText(p.error())), t.Orange, true, failHint(a)); return;
		default: break;
		}
		// 재생 전: 목록에서는 고른 채널, 재생 화면에서는 마지막 방송
		if (a.screen() == Screen::Player && p.hasChannel()) card(c, t, p.channel(), tr(S::Stopped), t.Gray, false, a.primaryLabel(), "A");
		else if (!a.rows().empty()) card(c, t, a.channels()[a.rows()[a.cursor()]], "", t.Gray, false, "");
		else
		{
			c.icon(320, 190, 128);
			c.text("Banana Air", 320, 300, Font::Title, t.Cream, Align::Center);
		}
	}

	void drawTop(Canvas& c, const App& a, const IScreenPlayer& player, bool fresh, const SysInfo& sys, int64_t now)
	{
		topScreen(c, a, player, fresh, sys, now);
		const App::VolumeCard& v = a.volumeCard();
		if ((v.percent < 0 && !a.sleepSoon()) || a.panelsOff() == PanelsOff::Both) return;
		// 머리글과 LIVE 표시, 채널명을 가리지 않는 자리. 바탕은 음량 막대가 원래 놓이는 색이라야 빈 칸도 보인다.
		// 바탕색이 그림과 비슷한 테마가 있어 테두리를 두른다
		const Theme& t = theme(a.state().theme);
		constexpr Rect r{136, 63, 368, 52};
		constexpr int cy = r.y + r.h / 2;
		t.toast(c, r, t.Track);
		t.toast(c, inset(r, 2), t.Bg);
		if (v.percent < 0)
		{
			std::string s = tr(S::SleepSoon);
			int x = 320 - (c.width(s, Font::Small) + 26) / 2;
			c.pixels(art::moon, x + 9, cy, t.Key);
			c.text(s, x + 26, cy, Font::Small, t.Cream);
			return;
		}
		c.text(tr(v.device ? S::DeviceVolume : S::Volume), r.x + 16, cy, Font::Small, t.Gray);
		t.volume(c, {r.x + 126, cy - 14, 172, 28}, v.percent);
		c.text(std::to_string(v.percent) + "%", r.x + r.w - 14, cy, Font::Small, t.Cream, Align::Right);
	}

	namespace
	{
		void toastLine(Canvas& c, const Theme& t, const App& a, Rect r)
		{
			t.toast(c, r, t.Surface);
			c.text(a.toast(), r.x + r.w / 2, r.y + r.h / 2, Font::Small, t.Cream, Align::Center, r.w - 20);
		}

		// 목록과 창에서 보이는 행보다 많을 때 오른쪽 끝에 두는 막대
		void scrollBar(Canvas& c, const Theme& t, Rect r, float at, int total)
		{
			int h = std::max(16, r.h * r.h / total);
			c.fill({632, r.y + (int)((r.h - h) * at / (total - r.h)), 4, h}, t.Muted);
		}

		void drawList(Canvas& c, const Theme& t, const App& a, int64_t now)
		{
			for (int i = 0; i < 2; i++)
			{
				Rect k = lay::tabKey(i);
				t.button(c, k, Face::Sub, a.pressed() == App::HTab + 10 + i);
				c.text(i ? "R" : "L", k.x + k.w / 2, k.y + k.h / 2, Font::Body, t.Key, Align::Center);
			}
			for (int i = 0; i < TabCount; i++)
			{
				Rect r = lay::tab(i);
				bool on = (int)a.tab() == i;
				if (on) t.tab(c, r);
				else if (a.pressed() == App::HTab + i) c.box({r.x + 6, r.y + 4, r.w - 12, r.h - 8}, t.Dim);
				c.text(tr(tabName(i)), r.x + r.w / 2, r.y + r.h / 2 - 1, Font::Body, on ? t.tabText : t.Gray, Align::Center);
			}

			const Playback& p = a.playback();
			int cy = lay::nowBar.y + lay::nowBar.h / 2;
			t.nowPanel(c, {lay::nowBar.x, lay::nowBar.y, lay::nowBar.w + lay::groupBox.w, lay::nowBar.h - 4});
			if (p.hasChannel())
			{
				bool playing = p.state() == PlayState::Playing, failed = p.state() == PlayState::Failed;
				if (playing) c.pixels(art::play, 36, cy, t.Mint);
				else if (failed) alertMark(c, t, {24, cy - 13, 24, 26});
				else if (p.active()) c.pixels(art::dot, 36, cy, (now / 400) % 2 ? t.Mint : t.Line);
				else c.pixels(art::stop, 36, cy, t.Gray);
				std::string s = playing ? "" : tr(p.active() ? S::Connecting : failed ? S::FailedShort : S::Stopped);
				int sw = s.empty() ? 0 : c.width(s, Font::Small) + 14;
				int w = c.text(p.channel().label(), 58, cy, Font::Body, playing ? t.Cream : failed ? t.Orange : t.Gray, Align::Left, 366 - sw);
				if (sw) c.text(s, 58 + w + 14, cy, Font::Small, t.Gray);
			}
			else c.text(tr(S::NothingPlaying), 28, cy, Font::Small, t.Gray);
			constexpr Rect group = lay::groupBox;
			constexpr int arrow = group.x + group.w - 34;
			t.field(c, {group.x + 6, group.y + 6, group.w - 22, group.h - 14}, a.pressed() == App::HGroup);
			c.pixels(art::down, arrow, cy, t.Key);
			c.text(a.groupName(), arrow - 18, cy, Font::Body, t.Cream, Align::Right, group.w - 66);

			auto& rows = a.rows();
			if (rows.empty())
			{
				static const S why[TabCount][2] = {{S::NoTv, S::NoTvHint}, {S::NoRadio, S::NoRadioHint}, {S::NoFavorites, S::NoFavoritesHint}, {S::NoRecent, S::NoRecentHint}};
				c.text(tr(why[(int)a.tab()][0]), 320, 236, Font::Body, t.Cream, Align::Center);
				c.text(tr(why[(int)a.tab()][1]), 320, 274, Font::Small, t.Gray, Align::Center);
			}
			c.clip(&lay::list);
			bool mixed = a.tab() == Tab::Favorites || a.tab() == Tab::Recent;
			int first = (int)(a.scroll() / lay::RowH);
			for (int i = first; i < (int)rows.size() && i <= first + lay::Rows; i++)
			{
				const Channel& ch = a.channels()[rows[i]];
				int y = lay::ListY + i * lay::RowH - (int)std::lround(a.scroll()), m = y + lay::RowH / 2;
				bool cur = i == a.cursor(), on = a.isCurrent(ch) && p.state() == PlayState::Playing;
				Row r{{12, y + 2, 614, 44}, cur, a.pressed() == App::HRow + i};
				t.row(c, r);
				if (on) c.pixels(art::play, 36 + (cur ? t.markShift : 0), m, t.rowText(cur, true));
				t.number(c, 86, m, twoDigits(i + 1), r);
				c.text(ch.label(), 122, m, Font::Body, t.rowText(cur, on), Align::Left, mixed ? 360 : 430);
				if (mixed) c.text(kindName(ch.kind), 556, m, Font::Small, t.rowNote(cur), Align::Right);
				bool fav = a.favorite(ch.id);
				c.pixels(fav ? art::starOn : art::starOff, lay::StarX + 28, m, cur ? t.rowNote(true) : fav ? t.Yellow : t.Muted);
			}
			c.clip(nullptr);
			if ((int)rows.size() > lay::Rows) scrollBar(c, t, lay::list, a.scroll(), (int)rows.size() * lay::RowH);

			Rect controls = lay::control(0);
			t.controls(c, {0, controls.y, lay::W, controls.h});
			bool step = a.canStep(), has = p.hasChannel();
			for (int i = 0; i < 4; i++)
			{
				Rect r = lay::control(i);
				bool down = a.pressed() == App::HControl + i, dead = i == 1 ? !has : i != 3 && !step;
				t.button(c, r, Face::Normal, down);
				// 그림과 글을 함께 가운데에 둔다. 다음만 그림이 오른쪽이다
				int x = r.x + r.w / 2 + (i == 2 ? -12 : 12), y = r.y + r.h / 2;
				Color col = t.ink(Face::Normal, down, dead);
				std::string label = i == 1 && has ? a.primaryLabel() : tr(i == 0 ? S::Prev : i == 1 ? S::Stop : i == 2 ? S::Next : S::Menu);
				c.text(label, x, y, Font::Small, col, Align::Center);
				int w = c.width(label, Font::Small) / 2;
				bool isPlay = i == 1 && has && !p.active();
				if (i == 2) c.pixels(art::play, x + w + 17, y, col);
				else c.pixels(i == 0 ? art::back : i == 3 ? art::menu : isPlay ? art::play : art::stop, x - w - (i == 3 ? 19 : 17), y, col);
			}
			if (!a.toast().empty()) { toastLine(c, t, a, {16, 447, 608, 31}); return; }
			static const struct { const char* key; S what; } hints[4] = {{"A", S::Play}, {"B", S::Exit}, {"X", S::Favorite}, {"Y", S::Group}};
			int x = 16;
			for (auto& h : hints)
			{
				c.text(h.key, x, 463, Font::Small, t.Cream);
				x += 22;
				x += c.text(tr(h.what), x, 463, Font::Small, t.Gray) + 22;
			}
			int w = c.text(tr(S::PlayerScreen), 624, 463, Font::Small, t.Gray, Align::Right);
			c.text("SELECT", 624 - w - 8, 463, Font::Small, t.Cream, Align::Right);
		}

		void drawPlayer(Canvas& c, const Theme& t, const App& a, int64_t now)
		{
			const Playback& p = a.playback();
			const Channel& ch = p.channel();
			PlayState st = p.state();
			bool failed = st == PlayState::Failed || st == PlayState::Waiting, star = a.favorite(ch.id);
			c.text(ch.label(), TitleX, 38, Font::Title, t.Cream, Align::Left, 500);
			if (star) c.pixels(art::starOn, 598, 38, t.Yellow);
			Color col = failed ? t.Orange : st == PlayState::Playing ? t.Mint : st == PlayState::Stopped ? t.Gray : t.Key;
			int mark = TitleX + 10;
			if (failed) alertMark(c, t, {TitleX, 64, 24, 26});
			else if (st == PlayState::Playing) c.pixels(art::play, mark, 78, col);
			else if (st == PlayState::Stopped) c.pixels(art::stop, mark, 78, col);
			else c.pixels(art::dot, mark, 78, (now / 400) % 2 ? t.Line : col);
			// 채널이 많으면 번호가 길어지므로 상태는 그 앞에서 끝낸다
			int at = a.orderIndex(), n = a.orderCount(), room = OrderX - TitleX - 32;
			if (n) room -= 16 + c.text((at < 0 ? std::string("--") : twoDigits(at + 1)) + " / " + twoDigits(n), OrderX, 78, Font::Small, t.Gray, Align::Right);
			c.text(a.status(), TitleX + 32, 78, Font::Body, col, Align::Left, std::min(440, room));

			int v = a.volume();
			c.text(tr(S::Volume), 26, 124, Font::Small, t.Gray);
			c.text(std::to_string(v) + "%", 614, 124, Font::Small, t.Cream, Align::Right);
			t.volume(c, lay::volume, v);
			if (a.showsOutput())
			{
				Rect r = lay::output;
				t.field(c, r, a.pressed() == App::HOutput);
				std::string name = a.outputName();
				int w = std::min(c.width(name, Font::Small), r.w - 60), y = r.y + r.h / 2, x = r.x + (r.w - w - 17) / 2;
				c.text(name, x, y, Font::Small, t.Cream, Align::Left, r.w - 60);
				c.pixels(art::down, x + w + 17, y, t.Key);
			}

			const char* label[10] = {tr(S::Prev), tr(S::VolDown), a.primaryLabel(), tr(S::VolUp), tr(S::Next), tr(S::List), tr(S::Favorite), tr(S::Group), tr(S::Back), tr(S::Menu)};
			static const char* const key[10] = {"L", nullptr, "A", nullptr, "R", "SELECT", "X", "Y", "B", "START"};
			Rect first = lay::key(0), last = lay::key(4);
			t.keyPanel(c, {first.x, first.y, last.x + last.w - first.x, first.h});
			for (int i = 0; i < 10; i++)
			{
				Rect r = lay::key(i);
				Font f = i >= 5 || c.width(label[i], Font::Body) > r.w - 10 ? Font::Small : Font::Body;
				t.key(c, r, i == 2 ? Face::Main : i < 5 ? Face::Normal : Face::Sub,
					{label[i], f, key[i], i == 1 ? art::arrowL : art::arrowR, (i == 0 || i == 4) && !a.canStep(), a.pressed() == App::HKey + i});
			}

			if (!a.toast().empty()) toastLine(c, t, a, {20, 364, 600, 42});
			else if (st == PlayState::Failed) c.text(failHint(a), 30, 385, Font::Small, t.Gray, Align::Left, 580);
			else
			{
				bool song = !p.title().empty();
				int x = 56 + c.text(tr(!song ? S::Group : ch.kind == Kind::TV ? S::NowTv : S::NowRadio), 30, 385, Font::Small, t.Gray);
				c.text(song ? p.title() : ch.groupLabel(), x, 385, song ? Font::Body : Font::Small, t.Cream, Align::Left, 610 - x);
			}
			static const S foot[3] = {S::Info, S::ScreenOff, S::Exit};
			for (int i = 0; i < 3; i++)
			{
				Rect r = lay::foot(i);
				t.button(c, r, Face::Foot, a.pressed() == App::HFoot + i);
				c.text(tr(foot[i]), r.x + r.w / 2, r.y + r.h / 2, Font::Small, t.Gray, Align::Center);
			}
			if (a.canSkipVisual())
				for (int i = 0; i < 2; i++)
				{
					Rect r = lay::visual(i);
					t.button(c, r, Face::Foot, a.pressed() == App::HVisual + i);
					keyed(c, i ? "↓" : "↑", std::string(" ") + tr(!i ? S::NextVisual : a.state().visualFull ? S::VisualWide : S::VisualWhole), r.x + r.w / 2, r.y + r.h / 2, Font::Small, t.Cream, t.Gray);
				}
			if (!a.canFill()) return;
			Rect r = lay::fill;
			t.button(c, r, Face::Foot, a.pressed() == App::HFill);
			keyed(c, "↑", std::string("  ") + tr(a.state().fill ? S::OriginalSize : S::FillScreen), r.x + r.w / 2, r.y + r.h / 2, Font::Small, t.Cream, t.Gray);
		}

		void drawEmpty(Canvas& c, const Theme& t, const App& a)
		{
			c.text(tr(S::EmptyTitle), 320, 48, Font::Title, t.Cream, Align::Center);
			c.text(tr(S::EmptyHint), 320, 98, Font::Small, t.Cream, Align::Center);
			t.panel(c, {40, 128, 560, 176});
			c.text(tr(S::EmptyWhere), 64, 156, Font::Small, t.Gray);
			std::string dir = a.folder();
			// 기기의 /data는 카드의 최상위 폴더다
			bool card = startsWith(dir, "/data/");
			std::string where = card ? std::string(tr(S::SdCard)) + " / " + dir.substr(6) : dir;
			Font f = c.pick(where, Font::Body);
			auto lines = c.wrap(where, f, 512, 2);
			int y = lines.size() > 1 ? 181 : 190;
			for (auto& l : lines) { c.text(l, 64, y, f, t.Key); y += 25; }
			c.text("tv.m3u", 64, 250, Font::Body, t.Mint);
			c.text(tr(S::EmptyTvFile), 220, 250, Font::Small, t.Cream);
			c.text("radio.m3u", 64, 280, Font::Body, t.Mint);
			c.text(tr(S::EmptyRadioFile), 220, 280, Font::Small, t.Cream);
			static const struct { const char* key; S what; } act[4] = {{"A", S::TitlePhone}, {"X", S::Reload}, {"B", S::Exit}, {"START", S::Menu}};
			for (int i = 0; i < 4; i++)
			{
				Rect r = lay::empty(i);
				bool down = a.pressed() == App::HEmpty + i;
				t.button(c, r, i ? Face::Normal : Face::Main, down);
				Color col = t.ink(i ? Face::Normal : Face::Main, down);
				keyed(c, act[i].key, std::string("  ") + tr(act[i].what), r.x + r.w / 2, r.y + r.h / 2, Font::Body, i ? t.Key : col, col);
			}
			if (!a.toast().empty()) toastLine(c, t, a, {40, 447, 560, 31});
		}

		// QR 코드. 한 칸은 패널 픽셀의 정수배이고 둘레에 네 칸을 비운다. 카메라가 읽어야 하므로 테마 색을 쓰지 않는다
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

		void drawPhone(Canvas& c, const Theme& t, const App& a)
		{
			if (a.phone().empty())
			{
				c.text(tr(S::PhoneNoWifi), 320, 220, Font::Body, t.Cream, Align::Center);
				c.text(tr(S::PhoneNoWifiHint), 320, 260, Font::Small, t.Gray, Align::Center);
				if (!a.toast().empty()) toastLine(c, t, a, {24, 440, 592, 34});
				return;
			}
			drawQr(c, a.phone(), lay::qr);
			static const S steps[3] = {S::PhoneStep1, S::PhoneStep2, S::PhoneStep3};
			int y = lay::qrText.y + 14;
			for (int i = 0; i < 3; i++)
			{
				c.box({lay::qrText.x, y - 13, 26, 26}, t.badge);
				c.text(std::to_string(i + 1), lay::qrText.x + 13, y, Font::Small, t.Ink, Align::Center);
				Font f = c.pick(tr(steps[i]), Font::Small);
				for (auto& l : c.wrap(tr(steps[i]), f, lay::qrText.w - 38, 3)) { c.text(l, lay::qrText.x + 38, y, f, t.Cream); y += 26; }
				y += 20;
			}
			c.text(tr(S::PhoneOr), 28, 394, Font::Small, t.Gray);
			c.text(a.phone().substr(7), 28, 420, Font::Body, t.Key, Align::Left, 584);	// http://는 적지 않아도 열린다
			if (!a.toast().empty()) toastLine(c, t, a, {24, 440, 592, 34});
			else c.text(tr(S::PhoneNote), 28, 456, Font::Small, t.Gray, Align::Left, 584);
		}

		void drawCredits(Canvas& c, const Theme& t, const App& a)
		{
			c.icon(60, 108, 64);
			c.text("Banana Air " BA_VERSION, 104, 95, Font::Title, t.Cream);
			c.text(tr(S::CreditsMadeBy, Maker), 104, 124, Font::Small, t.Key);
			c.text(License, lay::credits.x + lay::credits.w - 12, 124, Font::Small, t.Key, Align::Right);
			for (int i = 0, y = lay::credits.y; i < CreditCount; i++)
			{
				const Credit& k = credits[i];
				const char* by = k.by ? k.by : tr(S::CreditsFromOs);
				int name = c.width(k.name, Font::Small);
				Rect r{lay::credits.x, y, lay::credits.w, lay::creditH(name, c.width(by, Font::Small), c.width(k.license, Font::Small))};
				bool two = r.h > 32;
				y += r.h;
				if (i % 2 == 0) c.box(r, t.Surface);	// 이름과 만든 이가 어느 짝인지 보이게 한 항목씩 걸러 칠한다
				c.text(k.name, r.x + 12, r.y + (two ? 12 : r.h / 2), Font::Small, t.Cream);
				c.text(by, r.x + 12 + (two ? 0 : name + 12), r.y + (two ? r.h - 12 : r.h / 2), Font::Small, t.Gray);
				c.text(k.license, r.x + r.w - 12, r.y + r.h / 2, Font::Small, t.Key, Align::Right);
			}
			if (!a.toast().empty()) toastLine(c, t, a, {24, 440, 592, 34});
			else c.text(tr(S::CreditsNote), 28, 456, Font::Small, t.Gray, Align::Left, 584);
		}

		void drawSearch(Canvas& c, const Theme& t, const App& a)
		{
			const Search& s = a.finder();
			Rect f = lay::findField, e = lay::findErase;
			int cy = f.y + f.h / 2, n = (int)s.found().size(), rows = a.modalRows();
			t.field(c, f, a.pressed() == App::HErase);
			c.pixels(art::erase, e.x + e.w / 2, cy, s.empty() ? t.Muted : t.Key);
			if (s.empty()) c.text(tr(S::SearchName), f.x + 18, cy, Font::Body, t.Gray);
			else
			{
				int count = c.text(tr(S::SearchFound, n), e.x - 8, cy, Font::Small, t.Gray, Align::Right), room = e.x - 8 - count - f.x - 34;
				std::string q = s.text();		// 길면 방금 친 쪽을 보여 준다
				for (size_t i = 0; c.width(q, Font::Body) > room && i < s.text().size();) { nextCodepoint(s.text(), i); q = "…" + s.text().substr(i); }
				int w = c.text(q, f.x + 14, cy, Font::Body, t.Cream);
				c.fill({f.x + 17 + w, cy - 12, 2, 24}, t.Key);
			}

			int mid = lay::FindY + rows * lay::ModalRowH / 2;
			if (s.empty())
			{
				S hints[3] = {S::SearchHint, S::None, S::None};
				int k = 1;
				if (s.korean()) hints[k++] = S::SearchKorean;
				if (s.chinese()) hints[k++] = S::SearchChinese;
				for (int i = 0; i < k; i++) c.text(tr(hints[i]), 320, mid + i * 36 - (k - 1) * 18, Font::Small, i ? t.Key : t.Cream, Align::Center);
			}
			else if (!n) c.text(tr(S::SearchNone), 320, mid, Font::Body, t.Cream, Align::Center);
			bool onKeys = a.letter() >= 0;
			for (int i = 0; i < rows && a.modalTop() + i < n; i++)
			{
				int k = a.modalTop() + i;
				const Channel& ch = a.channels()[s.found()[k]];
				Rect r = lay::findRow(i);
				bool on = !onKeys && k == a.modalCursor(), playing = a.isCurrent(ch) && a.playback().state() == PlayState::Playing;
				t.row(c, {{r.x, r.y + 2, r.w, 44}, on, a.pressed() == App::HModal + k});
				int y = r.y + r.h / 2;
				int name = c.text(ch.label(), r.x + RowX, y, Font::Body, t.rowText(on, playing), Align::Left, 380);
				int x = r.x + r.w - RowX;
				if (playing) { c.pixels(art::play, x - 7, y, t.rowText(on, true)); x -= 26; }
				c.text(std::string(kindName(ch.kind)) + " · " + ch.groupLabel(), x, y, Font::Small, t.rowNote(on), Align::Right, x - r.x - RowX - name - 16);
			}
			if (n > rows) scrollBar(c, t, {0, lay::FindY, 0, rows * lay::ModalRowH}, (float)a.modalTop() * lay::ModalRowH, n * lay::ModalRowH);

			// 더 쳐도 찾을 것이 없는 글자는 흐리게
			for (int i = 0; i < (int)s.keys().size(); i++)
			{
				char32_t k = s.keys()[i];
				Rect r = lay::findKey(rows, i);
				r = {r.x + 2, r.y + 2, r.w - 4, r.h - 4};
				bool on = i == a.letter(), down = a.pressed() == App::HLetter + i, dead = !s.leads(k);
				if (on) t.cursor(c, r);
				else t.button(c, r, Face::Foot, down);
				c.text(utf8(k), r.x + r.w / 2, r.y + r.h / 2, Font::Body, on ? t.rowText(true, false) : t.ink(Face::Foot, down, dead), Align::Center);
			}
			if (!a.toast().empty()) { toastLine(c, t, a, {16, 447, 608, 31}); return; }
			int x = 16;
			for (int i = 0; i < 2; i++)
			{
				c.text(i ? "X" : "A", x, 463, Font::Small, t.Cream);
				x += 22;
				x += c.text(tr(i ? S::Delete : onKeys ? S::SearchType : S::Play), x, 463, Font::Small, t.Gray) + 22;
			}
			int w = c.text(tr(onKeys ? S::SearchResults : S::SearchKeys), 624, 463, Font::Small, t.Gray, Align::Right);
			c.text("START", 624 - w - 8, 463, Font::Small, t.Cream, Align::Right);
		}

		void drawModal(Canvas& c, const Theme& t, const App& a)
		{
			Modal m = a.modal();
			if (a.asking())
			{
				c.fill({0, 0, 640, 480}, rgb(0, 170));
				t.panel(c, {70, 130, 500, 220});
				bool swap = m == Modal::BlueSwap, blue = m == Modal::BlueOn, del = m != Modal::Exit && !blue && !swap;
				c.text(tr(m == Modal::DropList ? S::ListDeleteAsk : del ? S::DeleteAsk : blue ? S::BlueAsk : swap ? S::BlueSwapAsk : S::ExitAsk), 320, swap ? 160 : del || blue ? 172 : 190, Font::Body, t.Cream, Align::Center);
				std::string what = m == Modal::DropList ? a.picked() ? a.picked()->label() : "" : del && a.detail() ? a.detail()->label() : "";
				if (!what.empty()) c.text(what, 320, 216, Font::Body, t.Key, Align::Center, 460);
				if (blue) c.text(tr(S::BlueAskNote), 320, 216, Font::Small, t.Gray, Align::Center, 460);
				if (swap)
				{
					c.text(a.picking().name, 320, 196, Font::Body, t.Key, Align::Center, 460);
					if (!a.bluetooth().audio.empty()) c.text(tr(S::BlueSwapNote, a.bluetooth().audioName), 320, 232, Font::Small, t.Gray, Align::Center, 460);
				}
				const S b[2] = {S::Cancel, del ? S::Delete : blue ? S::TurnOn : swap ? S::BlueSwap : S::Exit};
				for (int i = 0; i < 2; i++)
				{
					Rect r = lay::confirm(i);
					bool on = a.modalCursor() == i;
					if (on) t.cursor(c, r);
					else t.button(c, r, Face::Normal, a.pressed() == App::HConfirm + i);
					c.text(tr(b[i]), r.x + r.w / 2, r.y + r.h / 2, Font::Body, t.rowText(on, false), Align::Center);
				}
				return;
			}
			static const S titles[] = {S::None, S::Menu, S::TitleGroups, S::TitleDetail, S::TitleSettings, S::TitleReport, S::None, S::TitlePhone, S::None, S::TitleCredits, S::None, S::TitlePhone, S::TitleCountries, S::None, S::None, S::TitleAbout, S::TitleGeneral, S::TitleDisplay, S::TitleSound, S::TitleOutput, S::TitleReceivers, S::OutBlue, S::None, S::None};
			c.fill({0, 0, 640, 480}, t.Bg);
			if (m == Modal::Search) drawSearch(c, t, a);
			else c.text(m == Modal::List ? a.picked() ? a.picked()->label() : "" : tr(titles[(int)m]) + std::string(m == Modal::Countries ? std::string(" · ") + (a.shelf() == App::Shelf::RadioBrowser ? kindName(Kind::Radio) : App::shelfName(a.shelf())) : ""), 28, 37, Font::Title, t.Cream, Align::Left, 470);
			Rect x = lay::modalClose();
			t.button(c, x, Face::Normal, a.pressed() == App::HModalClose);
			keyed(c, "B", std::string(" ") + tr(S::Close), x.x + x.w / 2, x.y + x.h / 2, Font::Small, t.Key, t.Cream);
			if (m == Modal::Search) return;

			if (m == Modal::Detail)
			{
				const Channel* d = a.detail();
				if (!d) return;
				int y = 108;
				std::string name = d->label();
				Font f = c.pick(name, Font::Title);
				for (auto& l : c.wrap(name, f, 584, 5)) { c.text(l, 28, y, f, t.Cream); y += 38; }
				y += 10;
				std::string rows[3][2] = {{tr(S::Kind), kindName(d->kind)}, {tr(S::Group), d->groupLabel()}, {tr(S::ListFile), a.sourceName(*d) + (d->line && !d->list ? "  " + tr(S::LineNo, d->line) : "")}};
				if (!d->land.empty() && rows[1][1] != countryName(d->land)) rows[1][1] += " · " + countryName(d->land);
				for (auto& r : rows)
				{
					c.text(r[0], 28, y, Font::Small, t.Gray);
					c.text(r[1], 160, y, Font::Body, t.Cream, Align::Left, 452);
					y += 40;
				}
				bool added = a.isAdded(*d);
				if (!a.toast().empty()) toastLine(c, t, a, {24, added ? 384 : 440, 592, 34});
				if (!added) return;
				Rect r = lay::deleteRow;
				t.button(c, r, Face::Normal, a.pressed() == App::HDelete);
				keyed(c, "X", std::string("  ") + tr(S::DeleteThis), r.x + r.w / 2, r.y + r.h / 2, Font::Body, t.Key, t.Cream);
				return;
			}
			if (m == Modal::Phone) { drawPhone(c, t, a); return; }
			if (m == Modal::Credits) { drawCredits(c, t, a); return; }
			auto items = a.modalItems();
			static const std::vector<Group> none;
			auto& groups = m == Modal::Groups ? a.groups() : none;
			int shown = std::min(a.modalRows(), (int)items.size() - a.modalTop());
			for (int i = 0; i < shown; i++)
			{
				int k = a.modalTop() + i;
				Rect r = lay::modalRow(i);
				int cy = r.y + r.h / 2, right = r.x + r.w;
				bool pick = m != Modal::Report, on = pick && k == a.modalCursor();
				t.row(c, {{r.x, r.y + 2, r.w, r.h - 4}, on, pick && a.pressed() == App::HModal + k});
				size_t tab = items[k].find('\t');
				std::string left = items[k].substr(0, tab), value = tab == std::string::npos ? "" : items[k].substr(tab + 1);
				if (m == Modal::Report)
				{
					c.text(left, r.x + 12, cy, Font::Small, t.Key, Align::Left, 214);
					c.text(value, r.x + 230, cy, Font::Small, t.Cream, Align::Left, 356);
					continue;
				}
				bool chosen = m == Modal::Groups && a.chosen(groups[k]);
				int room = 440;
				if (m == Modal::Add)
				{
					if (value.empty()) c.pixels(art::play, right - 23, cy, on ? t.rowValue(true) : t.Muted);	// 다른 창을 여는 줄
					else room = r.w - RowX - 36 - c.text(value, right - 20, cy, Font::Small, t.rowNote(on), Align::Right);
				}
				bool output = m == Modal::Output, receiver = m == Modal::Receivers || m == Modal::Blue;
				if (output) chosen = a.outs()[k] == a.outNow();
				if (m == Modal::Blue) chosen = k < (int)a.bluetooth().devices.size() && a.bluetooth().devices[k].mac == a.bluetooth().audio && a.outNow() == App::Out::Blue;
				else if (receiver) chosen = a.state().cast && a.receivers()[k].id == a.state().speaker.id;
				if (output || receiver)
				{
					if (chosen && !(output && k)) c.pixels(art::check, right - 22, cy, t.rowText(on, true));
					if (output && k) c.pixels(art::play, right - 23, cy, on ? t.rowValue(true) : t.Muted);
				}
				bool soundOutput = m == Modal::Sound && k == App::OutputRow;
				if ((output || receiver || soundOutput) && !value.empty())
				{
					int most = receiver ? 206 : 250;
					room = r.w - RowX - 60 - std::min(most, c.width(value, Font::Small));
					c.text(value, right - 44, cy, Font::Small, t.rowNote(on), Align::Right, most);
				}
				c.text(left, r.x + RowX, cy, Font::Body, t.rowText(on, chosen), Align::Left, room);
				if (m == Modal::Groups)
				{
					if (chosen) c.pixels(art::check, right - 22, cy, t.rowText(on, true));
					c.text(std::to_string(groups[k].count), right - 42, cy, Font::Small, t.rowNote(on), Align::Right);
				}
				bool opens = soundOutput || m == Modal::Settings || (m == Modal::About && k != App::AutoItem);
				if (opens)		// 다른 창을 열거나 바로 하는 줄
				{
					if (a.update() != Upd::Looking || k != App::UpdateItem || m != Modal::About) c.pixels(art::play, right - 23, cy, on ? t.rowValue(true) : t.Muted);
					if (!soundOutput) c.text(value, right - 44, cy, Font::Body, t.rowValue(on), Align::Right);
				}
				else if (a.editingSettings() || m == Modal::About)
				{
					int w = c.text(value, right - 44, cy, Font::Body, t.rowValue(on), Align::Right);
					c.pixels(art::play, right - 23, cy, on ? t.rowValue(true) : t.Muted);
					c.pixels(art::back, right - 44 - w - 21, cy, on ? t.rowValue(true) : t.Muted);
				}
			}
			if (a.modalTop() > 0) c.pixels(art::up, 320, 80, t.Key);
			if (a.modalTop() + a.modalRows() < (int)items.size()) c.pixels(art::down, 320, 427, t.Key);
			if (m == Modal::About)
			{
				const Release& n = a.release();
				int y = lay::modalRow((int)items.size()).y + 28;
				auto line = [&](S name, const std::string& v) { c.text(tr(name), 28, y, Font::Small, t.Gray); c.text(v, 160, y, Font::Body, t.Cream); y += 38; };
				line(S::UpdInstalled, BA_VERSION);
				if (!n.version.empty()) line(S::UpdNew, n.version);
				c.text(a.updateNote(), 28, y + 6, Font::Body, a.update() == Upd::Failed ? t.Orange : a.update() == Upd::Ready ? t.Mint : t.Cream, Align::Left, 584);
			}
			if (m == Modal::Receivers && items.empty())
			{
				c.text(tr(a.foundNone() ? S::OutNone : S::OutLooking), 320, 220, Font::Body, t.Cream, Align::Center);
				if (a.foundNone()) c.text(tr(S::OutNoneHint), 320, 260, Font::Small, t.Gray, Align::Center);
			}
			std::string note;
			if (!a.toast().empty()) { toastLine(c, t, a, {24, 440, 592, 34}); return; }
			if (m == Modal::Output)
			{
				App::Out o = a.outs()[a.modalCursor()];
				note = o == App::Out::AirPlay ? tr(S::OutNote) : o == App::Out::Blue ? tr(S::OutBlueNote) : a.bluetooth().audio.empty() ? "" : tr(S::OutDropNote, a.bluetooth().audioName);
			}
			else if (m == Modal::Blue)
			{
				auto& b = a.bluetooth();
				if (!b.busy.empty()) note = b.stopping ? "" : tr(a.modalCursor() < (int)b.devices.size() && b.devices[a.modalCursor()].mac == b.busy ? S::BlueStop : S::BlueWait);
				else if (a.modalCursor() < (int)b.devices.size()) note = b.devices[a.modalCursor()].paired ? "" : tr(S::BluePairNote);
				else if (!b.starting) note = tr(S::BlueHint);
			}
			else if (m == Modal::Receivers) { if (!items.empty()) { auto& r = a.receivers()[a.modalCursor()]; note = r.asksCode() ? tr(S::OutCodeNote) : r.model(); } }
			else if (m == Modal::Report) note = tr(S::ReportNote, (int)a.issues().size());
			else if (m == Modal::Settings)
			{
				int k = a.modalCursor();
				if (k == App::GeneralRow) note = std::string(tr(S::SetLanguage)) + " · " + tr(S::SetStartTab);
				else if (k == App::DisplayRow) note = std::string(tr(S::SetTheme)) + " · " + tr(S::SetSystemAccent) + " · " + tr(S::SetWaves);
				else if (k == App::SoundRow)
				{
					note = std::string(tr(S::SetSounds)) + " · " + tr(S::SetSleep);
					if (a.hasOutput()) note += std::string(" · ") + tr(S::MenuOutput);
				}
			}
			else if (m == Modal::Sound)
			{
				if (a.modalCursor() == App::SoundsRow) note = tr(S::SoundsNote);
				else if (a.modalCursor() == App::SleepRow) note = a.sleepLeft() ? tr(S::SleepNoteOn, a.sleepLeft()) : tr(S::SleepNote);
			}
			else if (a.editingSettings()) note = tr(S::SetNote);
			else if (m == Modal::About) note = a.modalCursor() == App::AutoItem ? tr(S::UpdAutoNote) : a.modalCursor() == App::UpdateItem ? tr(S::UpdFrom) : "";
			else if (m == Modal::Menu && !a.writable()) note = tr(S::NotWritable);
			else if (m == Modal::Add) note = tr(a.modalCursor() == 0 ? S::AddPhoneNote : a.modalCursor() == 1 ? S::AddTvNote : a.modalCursor() == 2 ? S::AddFreeNote : a.modalCursor() == 3 ? S::AddRadioNote : a.modalCursor() - App::AddRows < (int)a.lists().size() ? S::AddListNote : S::AddStopNote);
			else if (m == Modal::List && a.importing() && a.picked() && a.picked()->id == a.incoming().id) note = tr(S::ListGetting, a.progress());
			else if (m == Modal::List && a.picked()) 
			{
				int id = a.picked()->id, twins = a.hiddenIn(id);
				note = tr(S::ChannelCount, a.listSize(id)) + (twins ? " · " + tr(S::ListTwins, twins) : "");
			}
			else if (m == Modal::Countries || (m == Modal::Groups && isCountryGroup(groups.back().key))) note = tr(S::JumpNote);
			if (!note.empty()) c.text(note, 28, 456, Font::Small, t.Gray, Align::Left, 584);
		}
	}

	void drawBottom(Canvas& c, const App& a, int64_t now)
	{
		const Theme& t = theme(a.state().theme);
		c.setModern(t.modern);
		if (a.panelsOff() != PanelsOff::None) { c.begin(Black); return; }
		c.begin(t.Bg);
		if (a.screen() == Screen::Player && a.playback().hasChannel()) drawPlayer(c, t, a, now);
		else if (a.emptyLibrary()) drawEmpty(c, t, a);
		else drawList(c, t, a, now);
		if (a.modal() != Modal::None) drawModal(c, t, a);
	}
}
