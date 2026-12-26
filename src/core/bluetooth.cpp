#include "bluetooth.h"
#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace ba
{
	namespace
	{
		std::string trimmed(const std::string& s)
		{
			size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
			return a == std::string::npos ? "" : s.substr(a, b - a + 1);
		}
		bool isKey(const std::string& line, const std::string& key)
		{
			size_t eq = line.find('=');
			return !line.empty() && line[0] != '#' && eq != std::string::npos && trimmed(line.substr(0, eq)) == key;
		}
	}

	bool validMac(const std::string& s)
	{
		if (s.size() != 17) return false;
		for (size_t i = 0; i < 17; i++)
			if (i % 3 == 2 ? s[i] != ':' : !((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'A' && s[i] <= 'F'))) return false;
		return true;
	}

	std::vector<BtDevice> parseBtDevices(const std::string& out, const std::set<std::string>& silent)
	{
		std::vector<BtDevice> r;
		std::istringstream in(out);
		for (std::string l; std::getline(in, l);)
		{
			std::string f[4];
			size_t at = 0;
			int n = 0;
			for (; n < 4; n++)
			{
				size_t t = l.find('\t', at);
				if (t == std::string::npos) break;
				f[n] = l.substr(at, t - at);
				at = t + 1;
			}
			if (n < 4 || !validMac(f[0])) continue;
			BtDevice d;
			d.mac = f[0];
			d.paired = f[1] == "1";
			d.connected = d.paired && f[2] == "1";	// a link without pairing carries no sound
			d.kind = f[3];
			d.name = trimmed(l.substr(at));
			for (char& c : d.name) if ((unsigned char)c < 32) c = ' ';
			if (d.name.empty()) d.name = d.mac;
			if (d.paired ? d.kind != "audio" : silent.count(d.mac) > 0) continue;
			if (std::none_of(r.begin(), r.end(), [&](const BtDevice& x) { return x.mac == d.mac; })) r.push_back(d);
		}
		auto rank = [](const BtDevice& d) { return d.connected ? 0 : d.paired ? 1 : 2; };
		std::stable_sort(r.begin(), r.end(), [&](const BtDevice& a, const BtDevice& b) { return rank(a) != rank(b) ? rank(a) < rank(b) : a.name < b.name; });
		return r;
	}

	std::set<std::string> silentAddresses(const std::string& objects)
	{
		std::set<std::string> r;
		std::string key, mac;
		std::istringstream in(objects);
		for (std::string l; std::getline(in, l);)
		{
			l = trimmed(l);
			size_t a = l.find("string \""), b = l.rfind('"');
			if (a == std::string::npos || b < a + 8) { key.clear(); continue; }
			std::string text = l.substr(a + 8, b - a - 8);
			if (a == 0) { key = text; continue; }
			if (key == "Address") mac = text;
			else if (key == "AddressType" && text == "random" && validMac(mac)) r.insert(mac);
			key.clear();
		}
		return r;
	}

	int ownVolume(const std::string& objects, const std::string& mac)
	{
		std::string dev = "/dev_" + mac + "/", key;
		std::replace(dev.begin(), dev.end(), ':', '_');
		bool here = false;
		std::istringstream in(objects);
		for (std::string l; std::getline(in, l);)
		{
			l = trimmed(l);
			if (l.compare(0, 12, "object path ") == 0) here = l.find(dev) != std::string::npos && l.find("/fd") != std::string::npos;	// the sound's transport
			size_t at = l.find("uint16 ");
			if (here && key == "string \"Volume\"" && at != std::string::npos) return std::max(0, std::min(127, atoi(l.c_str() + at + 7)));
			key = l;
		}
		return -1;
	}

	std::string settingOf(const std::string& conf, const std::string& key)
	{
		std::string r;
		std::istringstream in(conf);
		for (std::string l; std::getline(in, l);) if (isKey(l, key)) r = trimmed(l.substr(l.find('=') + 1));	// the last one counts
		return r;
	}

	std::string withSetting(const std::string& conf, const std::string& key, const std::string& value)
	{
		std::string out;
		bool done = false;
		std::istringstream in(conf);
		for (std::string l; std::getline(in, l);)
		{
			bool mine = isKey(l, key);
			if (mine && done) continue;
			out += (mine ? key + " = " + value : l) + "\n";
			done |= mine;
		}
		return done ? out : out + key + " = " + value + "\n";
	}
}
