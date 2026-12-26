// Bluetooth headphones and speakers, through BananaOS's own bluetooth script. Once one is connected, BananaOS makes it
// the sound device of every program, so radio, TV and the menu sounds all go there.
#pragma once
#include <set>
#include <string>
#include <vector>

namespace ba
{
	struct BtDevice
	{
		std::string mac, name, kind;			// kind is only known once it is paired: "audio", "gamepad", ...
		bool paired = false, connected = false;
		bool operator==(const BtDevice& o) const { return mac == o.mac && name == o.name && kind == o.kind && paired == o.paired && connected == o.connected; }
	};
	// The script's list without paired things that aren't for sound: connected first, then paired, then the others
	// Neither are the ones in silent, which can't play music
	std::vector<BtDevice> parseBtDevices(const std::string& out, const std::set<std::string>& silent = {});
	// From BlueZ's objects as dbus-send prints them: the addresses that only Bluetooth Low Energy uses ("random" ones).
	// Speakers often show such a second self for their phone app. Music needs the other one, which has the same name or
	// one without "LE" and shows up in pairing mode
	std::set<std::string> silentAddresses(const std::string& objects);
	bool validMac(const std::string& s);
	std::string withSetting(const std::string& conf, const std::string& key, const std::string& value);	// settings.conf with one value changed
	int ownVolume(const std::string& objects, const std::string& mac);		// 0-127 from the same objects, -1 when the device has no volume of its own
	std::string settingOf(const std::string& conf, const std::string& key);

	struct BtState
	{
		bool on = false, starting = false, searching = false, stopping = false;	// stopping: the connection is being given up
		std::string audio, audioName;			// the address and name of the one that plays now, or empty
		std::string busy;						// the address being connected
		int volume = -1;						// percent, of the device that plays. -1 until it is known
		std::vector<BtDevice> devices;
		bool operator==(const BtState& o) const { return on == o.on && starting == o.starting && searching == o.searching && stopping == o.stopping && audio == o.audio && audioName == o.audioName && busy == o.busy && volume == o.volume && devices == o.devices; }
	};

	enum class BtErr { None, Off, Pair, Connect, NoSound, Stopped };		// Off: Bluetooth didn't turn on
	struct BtEvent { BtErr err = BtErr::None; std::string name; };	// None: the sound plays there now

	class IBluetooth		// nothing here waits: the answers come through poll and done
	{
	public:
		virtual ~IBluetooth() {}
		virtual bool usable() const = 0;			// BananaOS has the script
		virtual void look(bool on) = 0;				// keeps the list fresh while on, and searches once at the start
		virtual void search() = 0;
		virtual void turnOn() = 0;					// as BananaOS's Settings do it, so it stays on
		virtual void use(const BtDevice& d) = 0;	// pairs when needed, and connects
		virtual void stop() = 0;					// gives up the connection being made: done says Stopped, or None when it was too late
		virtual void setVolume(int percent) = 0;	// the device's own volume
		virtual void leave() = 0;					// disconnects the one that plays
		virtual bool poll(BtState& s) = 0;			// true when something has changed
		virtual bool done(BtEvent& e) = 0;			// once for each turnOn that failed and each use
	};
}
