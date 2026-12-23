// 모의 재생기. 주소에 denied, format, network, silent가 들어 있으면 그 상황을 흉내 낸다.
#include "player.h"
#include <cmath>
#include <deque>
#include <vector>

namespace ba
{
	namespace
	{
		class MockPlayer : public IScreenPlayer
		{
		public:
			void open(uint64_t r, const Channel& c) override { req = r; ch = c; openedAt = -1; started = false; have = false; }
			void close() override { req = 0; started = have = false; q.clear(); }
			bool poll(PlayerEvent& e) override { if (q.empty()) return false; e = q.front(); q.pop_front(); return true; }
			void setVolume(int v) override { volume = v; }
			float level() const override { return started && volume ? 0.35f + 0.3f * std::sin(clock / 170.f) * std::sin(clock / 610.f) : 0; }
			const Picture* picture() const override { return have ? &pic : nullptr; }

			bool pump(int64_t now, int& waitMs) override
			{
				waitMs = 33;
				if (!req) return false;
				if (openedAt < 0) openedAt = now;
				clock = now;
				auto has = [&](const char* w) { return ch.url.find(w) != std::string::npos; };
				if (!started)
				{
					if (now - openedAt < 500 || has("silent")) return false;
					Err e = has("denied") ? Err::Denied : has("format") ? Err::Unsupported : has("network") ? Err::Network : Err::None;
					if (e != Err::None) { q.push_back({PlayerEvent::Error, req, e, ""}); req = 0; return false; }
					started = true;
					q.push_back({PlayerEvent::FirstOutput, req, Err::None, ""});
					if (ch.kind == Kind::Radio && !has("notitle")) q.push_back({PlayerEvent::Title, req, Err::None, "Midnight Drive"});
				}
				if (now - lastProgress >= 250) { lastProgress = now; q.push_back({PlayerEvent::Progress, req, Err::None, ""}); }
				if (ch.kind != Kind::TV) return false;
				draw(now, has("4x3"));
				return true;
			}

		private:
			void draw(int64_t now, bool narrow)
			{
				int w = narrow ? 640 : 854, h = 480;
				y.resize(w * h); u.assign(w * h / 4, 128); v.assign(w * h / 4, 128);
				for (int j = 0; j < h; j++)
					for (int i = 0; i < w; i++)
					{
						bool edge = i < 4 || j < 4 || i >= w - 4 || j >= h - 4;	// 잘리지 않았는지 보이는 테두리
						y[j * w + i] = edge ? 235 : (uint8_t)(40 + 120 * j / h + ((i + now / 12) / 40 % 2 ? 24 : 0));
					}
				for (int j = 0; j < h / 2; j++)
					for (int i = 0; i < w / 2; i++) { u[j * w / 2 + i] = (uint8_t)(170 - 80 * j / (h / 2)); v[j * w / 2 + i] = (uint8_t)(100 + 60 * i / (w / 2)); }
				pic.plane[0] = y.data(); pic.plane[1] = u.data(); pic.plane[2] = v.data();
				pic.pitch[0] = w; pic.pitch[1] = pic.pitch[2] = w / 2;
				pic.w = w; pic.h = h; pic.aspect = narrow ? 4.0 / 3 : 16.0 / 9;
				have = true;
			}

			uint64_t req = 0;
			Channel ch;
			int64_t openedAt = -1, lastProgress = 0, clock = 0;
			bool started = false, have = false;
			int volume = 60;
			std::deque<PlayerEvent> q;
			std::vector<uint8_t> y, u, v;
			Picture pic;
		};
	}

	std::unique_ptr<IScreenPlayer> makeMockPlayer() { return std::unique_ptr<IScreenPlayer>(new MockPlayer); }
}
