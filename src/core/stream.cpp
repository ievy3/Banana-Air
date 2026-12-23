#include "stream.h"
#include "text.h"
#include <cstdlib>
#include <vector>

namespace ba
{
	std::string resolveUrl(const std::string& base, const std::string& ref)
	{
		size_t colon = ref.find(':'), slash = ref.find_first_of("/?#");
		if (colon != std::string::npos && (slash == std::string::npos || colon < slash)) return ref;	// 스킴이 있는 온전한 주소
		size_t s = base.find("://");
		if (s == std::string::npos) return ref;
		if (startsWith(ref, "//")) return base.substr(0, s + 1) + ref;
		size_t hostEnd = base.find_first_of("/?#", s + 3);
		std::string origin = base.substr(0, hostEnd), path = hostEnd == std::string::npos ? "/" : base.substr(hostEnd);
		size_t cut = path.find_first_of("?#");
		std::string query = cut == std::string::npos ? "" : path.substr(cut);
		path = path.substr(0, cut);
		if (path.empty()) path = "/";
		if (ref.empty()) return origin + path + query;
		if (ref[0] == '?') return origin + path + ref;
		std::string full = ref[0] == '/' ? ref : path.substr(0, path.rfind('/') + 1) + ref;
		size_t q = full.find_first_of("?#");
		std::string tail = q == std::string::npos ? "" : full.substr(q);
		full = full.substr(0, q);
		std::vector<std::string> seg;
		size_t i = 1;
		bool dir = false;
		while (i <= full.size())
		{
			size_t e = full.find('/', i);
			if (e == std::string::npos) e = full.size();
			std::string p = full.substr(i, e - i);
			dir = p == "." || p == "..";
			if (p == "..") { if (!seg.empty()) seg.pop_back(); }
			else if (p != ".") seg.push_back(p);
			i = e + 1;
		}
		std::string out;
		for (auto& p : seg) out += "/" + p;
		if (dir || out.empty()) out += "/";
		return origin + out + tail;
	}

	bool looksLikePlaylist(const std::string& h)
	{
		std::string s = startsWith(h, "\xEF\xBB\xBF") ? h.substr(3) : h;
		return startsWith(s, "#EXTM3U") || startsWith(lower(s), "[playlist]") || startsWith(s, "http://") || startsWith(s, "https://");
	}

	static std::string attr(const std::string& line, const std::string& key)
	{
		for (size_t i = line.find(key + "="); i != std::string::npos; i = line.find(key + "=", i + 1))
		{
			if (i && line[i - 1] != ',' && line[i - 1] != ':' && line[i - 1] != ' ') continue;
			size_t v = i + key.size() + 1;
			if (v < line.size() && line[v] == '"') { size_t e = line.find('"', v + 1); return line.substr(v + 1, e == std::string::npos ? e : e - v - 1); }
			size_t e = line.find(',', v);
			return line.substr(v, e == std::string::npos ? e : e - v);
		}
		return "";
	}

	SubPlaylist readSubPlaylist(const std::string& text, const std::string& base, int maxHeight)
	{
		SubPlaylist r;
		if (!looksLikePlaylist(text)) return r;
		struct Variant { std::string url; int height; long bw; bool video; };
		std::vector<Variant> vars;
		std::vector<std::string> plain;
		bool hls = false, separateAudio = false, blocked = false, locked = false;
		auto web = [](const std::string& u) { std::string l = lower(u.substr(0, 8)); return startsWith(l, "http://") || startsWith(l, "https://"); };
		std::string pending;
		size_t pos = 0;
		while (pos < text.size())
		{
			size_t e = text.find_first_of("\r\n", pos);
			std::string s = trim(text.substr(pos, e == std::string::npos ? e : e - pos));
			pos = e == std::string::npos ? text.size() : e + 1;
			if (s.empty()) continue;
			if (startsWith(s, "#EXT-X-STREAM-INF:")) { pending = s; continue; }
			if (startsWith(s, "#EXT-X-MEDIA:") && attr(s, "TYPE") == "AUDIO" && !attr(s, "URI").empty()) separateAudio = true;
			if (startsWith(s, "#EXT-X-")) hls = true;
			if (startsWith(s, "#EXT-X-KEY:") || startsWith(s, "#EXT-X-MAP:") || startsWith(s, "#EXT-X-MEDIA:"))
			{
				std::string uri = attr(s, "URI"), method = startsWith(s, "#EXT-X-KEY:") ? attr(s, "METHOD") : "";
				if (!method.empty() && method != "NONE" && method != "AES-128") locked = true;
				else if (!uri.empty() && !web(resolveUrl(base, uri))) blocked = true;
			}
			if (s[0] == '#' || s[0] == '[') continue;
			std::string low = lower(s.substr(0, 4));
			if (startsWith(low, "file") && s.find('=') != std::string::npos && s.find('=') < 8) s = trim(s.substr(s.find('=') + 1));	// .pls의 File1=
			else if (s.find('=') != std::string::npos && s.find("://") == std::string::npos && !hls && pending.empty()) continue;		// .pls의 다른 줄
			if (!pending.empty())
			{
				std::string res = attr(pending, "RESOLUTION"), codecs = attr(pending, "CODECS");
				size_t x = res.find('x');
				int h = x == std::string::npos ? 0 : atoi(res.c_str() + x + 1);
				bool audioOnly = !codecs.empty() && !h && codecs.find("avc") == std::string::npos && codecs.find("hvc") == std::string::npos && codecs.find("hev") == std::string::npos;
				vars.push_back({resolveUrl(base, s), h, atol(attr(pending, "BANDWIDTH").c_str()), !audioOnly});
				pending.clear();
			}
			else plain.push_back(resolveUrl(base, s));
		}
		if (hls)
		{
			for (auto& p : plain) blocked |= !web(p);
			if (locked || blocked) { r.type = locked ? SubPlaylist::Locked : SubPlaylist::Blocked; return r; }
		}
		if (!vars.empty())
		{
			if (separateAudio) { r.type = SubPlaylist::HlsKeep; return r; }
			bool anyVideo = false;
			for (auto& v : vars) anyVideo |= v.video;
			const Variant *best = nullptr, *least = nullptr;
			auto less = [](const Variant& a, const Variant& b) { return a.height != b.height ? a.height < b.height : a.bw < b.bw; };
			for (auto& v : vars)
			{
				if (anyVideo && !v.video) continue;
				if (!least || less(v, *least)) least = &v;
				if (v.height <= maxHeight && (!best || less(*best, v))) best = &v;
			}
			const Variant* v = best ? best : least;
			r.type = SubPlaylist::Goto;
			r.url = v->url;
			r.height = v->height;
			return r;
		}
		if (hls) { r.type = SubPlaylist::HlsMedia; return r; }
		for (auto& p : plain)
			if (web(p)) { r.type = SubPlaylist::Goto; r.url = p; return r; }
		r.type = SubPlaylist::Empty;
		return r;
	}

	std::string icyTitle(const std::string& p)
	{
		size_t a = p.find("StreamTitle='");
		if (a == std::string::npos) return "";
		a += 13;
		size_t e = p.find("';", a);
		if (e == std::string::npos) e = p.rfind('\'');
		if (e == std::string::npos || e < a) return "";
		std::string t = trim(p.substr(a, e - a));
		if (!validUtf8(t) || t == "-") return "";
		return t;
	}
}
