#include "lists.h"
#include "countries.h"
#include "json.h"
#include "text.h"
#include <algorithm>

namespace ba
{
	namespace
	{
		const char* const Org = "https://iptv-org.github.io/iptv/";

		struct Parts { std::string host, path, query; };	// 호스트는 소문자, 계정과 포트 번호는 뺀다

		Parts split(const std::string& url)
		{
			Parts p;
			size_t s = url.find("://");
			if (s == std::string::npos) return p;
			size_t end = url.find_first_of("/?#", s + 3), cut = url.find_first_of("?#", s + 3);
			std::string h = url.substr(s + 3, end == std::string::npos ? end : end - s - 3);
			h = h.substr(h.rfind('@') + 1);
			if (h[0] != '[') h = h.substr(0, h.find(':'));
			p.host = lower(h);
			if (end != std::string::npos && url[end] == '/') p.path = url.substr(end, cut == std::string::npos ? cut : cut - end);
			if (cut != std::string::npos && url[cut] == '?') p.query = url.substr(cut + 1, url.find('#', cut) - cut - 1);
			return p;
		}

		const char* const Stations = "/m3u/stations/";
		const char* const Free = "https://raw.githubusercontent.com/Free-TV/IPTV/master/";
		const struct { const char *code, *name; } freeTv[] = {
#define FREETV(code, name) {code, name},
#include "freetv.inc"
#undef FREETV
		};

		std::string freeTvCode(const std::string& name)
		{
			for (auto& f : freeTv) if (name == f.name) return f.code;
			return "";
		}

		bool endsWith(const std::string& s, const char* e) { std::string x = e; return s.size() >= x.size() && s.compare(s.size() - x.size(), x.size(), x) == 0; }
	}

	std::string LinkedList::land() const
	{
		std::string p = lower(split(url).path), c;
		size_t at = p.rfind('/');
		if (at == std::string::npos) return "";
		std::string dir = p.substr(0, at), file = p.substr(at + 1);
		if (isIptvOrg(url) && endsWith(dir, "/countries") && endsWith(file, ".m3u")) c = file.substr(0, file.size() - 4);
		else if (isRadioBrowser(url) && endsWith(dir, "/bycountrycodeexact")) c = file;
		else if (isFreeTv(url) && startsWith(file, "playlist_") && endsWith(file, ".m3u8")) return freeTvCode(file.substr(9, file.size() - 14));
		if (c.size() != 2 || c[0] < 'a' || c[0] > 'z' || c[1] < 'a' || c[1] > 'z') return "";
		return c == "gb" ? "uk" : c;
	}

	std::string LinkedList::label() const
	{
		if (!name.empty()) return name;
		Parts p = split(url);
		std::string file = p.path.substr(p.path.rfind('/') + 1), country = land();
		if (isRadioBrowser(url)) return "Radio Browser" + (!country.empty() ? " · " + countryName(country) : file.empty() || file.find('%') != std::string::npos ? "" : " · " + file);
		if (p.host == "iptv-org.github.io")
		{
			std::string stem = file.substr(0, file.rfind('.'));
			if (stem == "index") return std::string("iptv-org · ") + tr(S::AllCountries);
			return "iptv-org · " + (country.empty() ? stem : countryName(country));
		}
		if (isFreeTv(url))
		{
			std::string stem = file.substr(0, file.rfind('.'));
			if (stem == "playlist") return std::string("Free-TV · ") + tr(S::AllCountries);
			return "Free-TV · " + (!country.empty() ? countryName(country) : startsWith(stem, "playlist_") ? stem.substr(9) : stem);
		}
		return endsWith(lower(file), ".m3u") || endsWith(lower(file), ".m3u8") ? p.host + " · " + file : p.host;
	}

	std::string listsJson(const std::vector<LinkedList>& v)
	{
		Json a = Json::array();
		for (auto& l : v)
			a.a.push_back(Json::object().set("id", l.id).set("kind", l.kind == Kind::Radio ? "radio" : "tv").set("url", l.url).set("name", l.name));
		return Json::object().set("version", 1).set("lists", a).dump() + "\n";
	}

	bool readLists(const std::string& json, std::vector<LinkedList>& out)
	{
		Json j;
		out.clear();
		if (!Json::parse(json, j) || j.type != Json::Object) return false;
		for (auto& x : j["lists"].a)
		{
			LinkedList l;
			l.id = x["id"].num(0);
			l.url = x["url"].str();
			l.kind = x["kind"].str() == "radio" || isRadioBrowser(l.url) ? Kind::Radio : Kind::TV;		// 0.0.15는 Radio Browser의 목록을 TV로 넣기도 했다
			l.name = x["name"].str();
			bool twice = false;
			for (auto& o : out) twice |= o.id == l.id;
			if (l.id > 0 && !twice && urlProblem(l.url) == S::None && out.size() < MaxLists) out.push_back(l);
		}
		return true;
	}

	std::string iptvOrgList(const std::string& country) { return Org + (country.empty() ? "index" : "countries/" + country) + ".m3u"; }

	bool isIptvOrg(const std::string& url) { return split(url).host == "iptv-org.github.io"; }

	// 한도를 적지 않으면 1,000개만 온다. 끊긴 방송국은 빼고 받는다
	std::string radioBrowserList(const std::string& country)
	{
		std::string c = country == "uk" ? "gb" : country;
		for (char& x : c) x -= 32;
		return std::string("https://all.api.radio-browser.info") + Stations + "bycountrycodeexact/" + c + "?hidebroken=true&order=clickcount&reverse=true&limit=100000";
	}

	bool isRadioBrowser(const std::string& url) { return endsWith("." + split(url).host, ".api.radio-browser.info"); }

	std::string freeTvList(const std::string& country)
	{
		for (auto& f : freeTv) if (country == f.code) return std::string(Free) + "playlists/playlist_" + f.name + ".m3u8";
		return std::string(Free) + "playlist.m3u8";
	}

	bool isFreeTv(const std::string& url)
	{
		Parts p = split(url);
		return p.host == "raw.githubusercontent.com" && startsWith(lower(p.path), "/free-tv/iptv/");
	}

	std::vector<std::string> freeTvCountries()
	{
		std::vector<std::string> v;
		for (auto& f : freeTv) v.push_back(f.code);
		std::sort(v.begin(), v.end(), countryBefore);
		return v;
	}

	void tidyFreeTv(Channel& c)
	{
		// "Hong Kong" -> hong_kong, "日本 / Japan" -> japan
		size_t slash = c.group.rfind("/ ");
		std::string name = lower(slash == std::string::npos ? c.group : c.group.substr(slash + 2));
		std::replace(name.begin(), name.end(), ' ', '_');
		std::string code = freeTvCode(name);
		if (!code.empty()) { c.land = code; c.group.clear(); }
		// U+24B6 to U+24CF: G is for channels that only open in their own country. iptv-org writes that out, so do the same
		bool local = false;
		for (size_t n; (n = c.name.size()) >= 3 && c.name[n - 3] == '\xE2' && (c.name[n - 2] == '\x92' || c.name[n - 2] == '\x93');)
		{
			local |= c.name.compare(n - 3, 3, "Ⓖ") == 0;
			c.name = trim(c.name.substr(0, n - 3));
		}
		if (local) c.name += " [Geo-blocked]";
	}

	bool mayBeList(const std::string& url)
	{
		Parts p = split(url);
		return (isRadioBrowser(url) && startsWith(p.path, Stations)) || (isFreeTv(url) && endsWith(lower(p.path), ".m3u8")) || endsWith(lower(p.path), ".m3u") || lower(p.query).find("type=m3u") != std::string::npos;
	}

	std::string listAddress(const std::string& url)
	{
		Parts p = split(url);
		std::string path = p.path;
		while (!path.empty() && path.back() == '/') path.pop_back();
		if (p.host == "www.github.com") p.host = "github.com";
		if ((p.host == "github.com" && lower(path) == "/iptv-org/iptv") || (p.host == "iptv-org.github.io" && (path.empty() || path == "/iptv"))) return iptvOrgList("");
		if (p.host == "github.com" && lower(path) == "/free-tv/iptv") return freeTvList("");
		size_t blob = path.find("/blob/");
		if (p.host == "github.com" && blob != std::string::npos && (endsWith(lower(path), ".m3u") || endsWith(lower(path), ".m3u8"))) return "https://raw.githubusercontent.com" + path.substr(0, blob) + path.substr(blob + 5);
		return url;
	}

	bool isChannelList(const std::string& text, Kind kind, int least)
	{
		int entries = 0;
		bool tagged = false;
		for (size_t pos = 0; pos < text.size();)
		{
			size_t e = text.find_first_of("\r\n", pos), start = text.find_first_not_of(" \t", pos);
			if (start != std::string::npos && text[start] == '#')
			{
				std::string low = lower(text.substr(start, 8));
				if (startsWith(low, "#ext-x-")) return false;	// HLS
				if (low == "#extinf:")
				{
					std::string line = lower(text.substr(start, std::min<size_t>(1024, e == std::string::npos ? e : e - start)));
					if (line.find("tvg-") != std::string::npos || line.find("group-title=") != std::string::npos) tagged = true;
					entries++;
				}
				else if (low == "#radiobr") tagged = true;	// #RADIOBROWSERUUID
			}
			if (e == std::string::npos) break;
			pos = e + 1;
		}
		// 라디오의 .m3u는 한 방송의 예비 주소를 여럿 적기도 한다
		return entries >= (tagged ? least : kind == Kind::TV ? 2 : 11);
	}
}
