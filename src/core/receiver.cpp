#include "receiver.h"
#include "text.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace ba
{
	namespace
	{
		constexpr const char* Service = "_airplay._tcp.local";
		constexpr int A = 1, PTR = 12, TXT = 16, SRV = 33;
		constexpr int64_t Forget = 20000;
		constexpr size_t MaxEntries = 100;

		// Labels joined by 0x1F, because a speaker's name may contain dots. False when the packet is broken
		constexpr char Sep = '\x1f';
		bool readName(const uint8_t* p, size_t n, size_t& at, std::string& out)
		{
			out.clear();
			size_t i = at;
			bool jumped = false;
			for (int hops = 0; i < n;)
			{
				int len = p[i];
				if (len >= 0xC0)
				{
					if (i + 1 >= n || ++hops > 20) return false;
					if (!jumped) at = i + 2;
					jumped = true;
					i = (len & 63) << 8 | p[i + 1];
					continue;
				}
				if (len > 63) return false;
				i++;
				if (!len) { if (!jumped) at = i; return true; }
				if (i + len > n || out.size() > 255) return false;
				if (!out.empty()) out += Sep;
				out.append((const char*)p + i, len);
				i += len;
			}
			return false;
		}

		std::string joined(std::string dotted) { std::replace(dotted.begin(), dotted.end(), '.', Sep); return dotted; }

		std::string query(const std::string& name, std::initializer_list<int> types)
		{
			std::string q("\0\0\0\0\0", 5), wire;
			q += (char)types.size();
			q.append(6, '\0');
			for (size_t i = 0; i <= name.size();)
			{
				size_t e = std::min(name.find(Sep, i), name.size());
				wire += (char)(e - i);
				wire += name.substr(i, e - i);
				i = e + 1;
			}
			wire += '\0';
			for (int t : types) { q += wire; q += '\0'; q += (char)t; q += '\0'; q += '\1'; }
			return q;
		}

		bool endsWith(const std::string& s, const std::string& e) { return s.size() > e.size() && s.compare(s.size() - e.size(), e.size(), e) == 0; }
	}

	std::string Receiver::field(const char* key) const
	{
		// Values may contain spaces: the value ends where the next "word=" begins
		std::string k = std::string(key) + "=", s = " " + txt;
		size_t a = s.find(" " + k);
		if (a == std::string::npos) return "";
		a += k.size() + 1;
		size_t eq = s.find('=', a), e = eq == std::string::npos ? s.size() : s.rfind(' ', eq);
		return e == std::string::npos || e < a ? "" : s.substr(a, e - a);
	}

	std::string Receiver::model() const
	{
		std::string maker = field("manufacturer"), m = field("model");
		if (m.empty()) return maker;
		if (startsWith(m, "AppleTV")) return "Apple TV";
		if (startsWith(m, "AudioAccessory")) return "HomePod";
		if (startsWith(m, "Mac")) return "Mac";
		maker = maker.substr(0, maker.find(' '));
		return maker.empty() || startsWith(lower(m), lower(maker).c_str()) ? m : maker + " " + m;
	}

	bool Receiver::asksCode() const
	{
		return (strtoull(field("flags").c_str(), nullptr, 16) & 0x208) || field("pw") == "true" || field("pw") == "1";
	}

	bool validHost(const std::string& s)
	{
		unsigned a, b, c, d;
		char end;
		return s.size() <= 15 && s.find_first_not_of("0123456789.") == std::string::npos && sscanf(s.c_str(), "%u.%u.%u.%u%c", &a, &b, &c, &d, &end) == 4 && a && a < 256 && b < 256 && c < 256 && d < 256;
	}

	std::vector<std::string> MdnsList::questions(int64_t) const
	{
		std::vector<std::string> q = {query(joined(Service), {PTR})};
		for (auto& e : entries)
		{
			if (!e.second.port || e.second.txt.empty()) q.push_back(query(e.first, {SRV, TXT}));
			else if (!hosts.count(e.second.target)) q.push_back(query(e.second.target, {A}));
		}
		return q;
	}

	void MdnsList::take(const uint8_t* p, size_t n, int64_t now)
	{
		if (n < 12 || !(p[2] & 0x80)) return;		// answers only
		auto u16 = [&](size_t i) { return p[i] << 8 | p[i + 1]; };
		const std::string service = std::string(1, Sep) + joined(Service);
		size_t at = 12;
		std::string name, value;
		for (int i = u16(4); i > 0; i--) { if (!readName(p, n, at, name) || (at += 4) > n) return; }
		for (int i = u16(6) + u16(8) + u16(10); i > 0; i--)
		{
			if (!readName(p, n, at, name) || at + 10 > n) return;
			int type = u16(at);
			bool bye = !u16(at + 4) && !u16(at + 6);	// the time to live is 0
			size_t len = u16(at + 8), d = at + 10;
			if (d + len > n) return;
			at = d + len;
			name = lower(name);
			if (type == A && len == 4)
			{
				std::string ip = std::to_string(p[d]) + "." + std::to_string(p[d + 1]) + "." + std::to_string(p[d + 2]) + "." + std::to_string(p[d + 3]);
				if (!bye && validHost(ip) && !startsWith(ip, "169.254.") && hosts.size() < MaxEntries * 4) hosts[name] = ip;
				continue;
			}
			std::string full = name;
			if (type == PTR)
			{
				if (name != joined(Service) || !readName(p, n, d, value)) continue;
				full = value;
			}
			std::string key = lower(full);
			if ((type != PTR && type != SRV && type != TXT) || !endsWith(key, service)) continue;
			if (bye) { entries.erase(key); continue; }
			if (!entries.count(key) && entries.size() >= MaxEntries) continue;
			Entry& e = entries[key];
			e.seen = now;
			if (type == PTR) e.name = trim(full.substr(0, full.size() - service.size()));	// here the name keeps its capitals
			else if (type == SRV && len > 6)
			{
				size_t t = d + 6;
				if (!readName(p, n, t, value)) continue;
				e.port = u16(d + 4);
				e.target = lower(value);
			}
			else if (type == TXT)
			{
				std::string txt;
				for (size_t j = d; j < d + len;)
				{
					size_t l = std::min<size_t>(p[j], d + len - j - 1);
					if (l) txt += (txt.empty() ? "" : " ") + std::string((const char*)p + j + 1, l);
					j += l + 1;
				}
				for (char& c : txt) if ((unsigned char)c < ' ') c = ' ';
				if (validUtf8(txt)) e.txt = txt;
			}
		}
	}

	std::vector<Receiver> MdnsList::found() const
	{
		std::vector<Receiver> v;
		for (auto& x : entries)
		{
			const Entry& e = x.second;
			auto h = hosts.find(e.target);
			if (e.name.empty() || !validUtf8(e.name) || !e.port || e.txt.empty() || h == hosts.end()) continue;
			Receiver r;
			r.name = e.name;
			for (char& c : r.name) if ((unsigned char)c < ' ') c = ' ';		// a tab would split the row
			r.host = h->second;
			r.txt = e.txt;
			r.port = e.port;
			r.id = r.field("deviceid");
			if (r.id.empty()) r.id = r.name;
			v.push_back(r);
		}
		std::stable_sort(v.begin(), v.end(), [](const Receiver& a, const Receiver& b) { return lower(a.name) < lower(b.name); });
		return v;
	}

	void MdnsList::expire(int64_t now)
	{
		for (auto i = entries.begin(); i != entries.end();) i = now - i->second.seen > Forget ? entries.erase(i) : std::next(i);
	}
}
