// AirPlay speakers on the network, and the place the app hands its choice to.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ba
{
	struct Receiver
	{
		std::string id, name, host, txt;		// id stays the same when the address changes. txt is the mDNS TXT record
		int port = 7000;

		std::string field(const char* key) const;	// a value from txt
		std::string model() const;					// "Sonos Beam"
		bool asksCode() const;						// it announces that it wants to be paired first, as an Apple TV does
		bool operator==(const Receiver& o) const { return id == o.id && name == o.name && host == o.host && txt == o.txt && port == o.port; }
	};
	bool validHost(const std::string& s);			// a dotted IPv4 address

	enum class CastErr { None, Lost, Code };		// Code: the speaker wants a pairing code or a password

	class IOutputs
	{
	public:
		virtual ~IOutputs() {}
		virtual bool usable() const = 0;			// the sender program is there
		virtual void look(bool on) = 0;				// looks for speakers while on
		virtual bool poll(std::vector<Receiver>& r) = 0;	// true when the list has changed. Sorted by name
		// nullptr is this device. now: move a playing station there; otherwise it counts from the next one
		virtual void choose(const Receiver* r, bool now) = 0;
		virtual bool casting() const = 0;			// the radio goes to the speaker, not to this device
		virtual CastErr trouble() = 0;				// once after the radio has come back to this device by itself
	};

	// Puts mDNS answers together. No sockets, so it can be tested
	class MdnsList
	{
	public:
		std::vector<std::string> questions(int64_t now) const;	// packets to send
		void take(const uint8_t* p, size_t n, int64_t now);
		std::vector<Receiver> found() const;		// complete ones, sorted by name
		void expire(int64_t now);					// forgets those that stopped answering
	private:
		struct Entry { std::string name, target, txt; int port = 0; int64_t seen = 0; };
		std::map<std::string, Entry> entries;		// by lowercased full name
		std::map<std::string, std::string> hosts;	// lowercased host name to address
	};
}
