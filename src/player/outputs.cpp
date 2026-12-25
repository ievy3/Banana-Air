#include "outputs.h"
#include <unistd.h>

namespace ba
{
	namespace
	{
		class Outputs : public IOutputs
		{
		public:
			Outputs(std::shared_ptr<Speaker> s, std::string program) : speaker(std::move(s)), sender(std::move(program)), able(access(sender.c_str(), X_OK) == 0)
			{
				if (able) browser.reset(new MdnsBrowser);
			}
			bool usable() const override { return able; }
			void look(bool on) override { if (browser) browser->look(on); }
			bool poll(std::vector<Receiver>& r) override { return browser && browser->poll(r); }
			void choose(const Receiver* r, bool now) override
			{
				if (!able) return;
				AirPlayTarget t;
				t.sender = sender;
				if (r && validHost(r->host)) { t.host = r->host; t.txt = r->txt; t.port = r->port; }
				speaker->setAirPlay(t, now);
			}
			bool casting() const override { return speaker->casting(); }
			CastErr trouble() override { return speaker->trouble(); }
		private:
			std::shared_ptr<Speaker> speaker;
			const std::string sender;
			const bool able;
			std::unique_ptr<MdnsBrowser> browser;
		};

		class MockOutputs : public IOutputs		// a fixed list, for the screens
		{
		public:
			bool usable() const override { return true; }
			void look(bool on) override { if (on && !looking) asked = 0; looking = on; }
			bool poll(std::vector<Receiver>& r) override
			{
				if (!looking || ++asked != 30) return false;
				auto add = [&](const char* name, const char* txt) { Receiver x; x.id = x.name = name; x.host = "192.0.2.1"; x.txt = txt; r.push_back(x); };
				r.clear();
				add("Bedroom", "flags=0x4 model=Beam manufacturer=Sonos");
				add("Bedroom TV", "flags=0x18644 model=AppleTV14,1");
				add("Kitchen", "flags=0x4 model=WiiM Mini Receiver manufacturer=Linkplay Technology Inc.");
				add("Living Room with a very long speaker name", "flags=0x4 model=LSX II LT manufacturer=KEF");
				add("거실 스피커", "flags=0x4 model=One manufacturer=Sonos");
				return true;
			}
			void choose(const Receiver* r, bool) override { cast = r; }
			bool casting() const override { return cast; }
			CastErr trouble() override { return CastErr::None; }
		private:
			bool looking = false, cast = false;
			int asked = 0;
		};
	}

	std::unique_ptr<IOutputs> makeOutputs(std::shared_ptr<Speaker> s, const std::string& sender) { return std::unique_ptr<IOutputs>(new Outputs(std::move(s), sender)); }
	std::unique_ptr<IOutputs> makeMockOutputs() { return std::unique_ptr<IOutputs>(new MockOutputs); }
}
