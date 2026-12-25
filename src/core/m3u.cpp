#include "m3u.h"
#include "countries.h"
#include "text.h"
#include <cstdio>
#include <unordered_set>

namespace ba
{
	std::string groupLabel(const std::string& key) { return key == NoGroup ? tr(S::GroupOther) : isCountryGroup(key) ? countryName(key.substr(1)) : key; }

	std::string Channel::groupLabel() const
	{
		const std::string none = land.empty() ? tr(S::GroupOther) : countryName(land);
		if (group.empty()) return none;
		if (group.find(';') == std::string::npos) return group;
		std::string s;
		eachGroup(group, [&](const char* p, size_t n) { s += (s.empty() ? "" : ", ") + std::string(p, n); });
		return s.empty() ? none : s;
	}

	bool Channel::inGroup(const std::string& label) const
	{
		bool any = false, in = false;
		eachGroup(group, [&](const char* p, size_t n) { any = true; in |= n == label.size() && !label.compare(0, n, p, n); });
		return any ? in : label == tr(S::GroupOther);
	}

	std::string Channel::label() const
	{
		return !name.empty() ? name : tr(kind == Kind::TV ? S::AutoTv : S::AutoRadio, twoDigits(number));
	}

	bool isVideoPage(const std::string& url)
	{
		size_t s = url.find("://");
		if (s == std::string::npos) return false;
		std::string host = "." + lower(url.substr(s + 3, url.find_first_of("/?#:", s + 3) - s - 3));
		for (const char* site : {".youtube.com", ".youtu.be", ".twitch.tv", ".dailymotion.com"})
		{
			size_t n = std::string(site).size();
			if (host.size() >= n && host.compare(host.size() - n, n, site) == 0) return true;
		}
		return false;
	}

	S urlProblem(const std::string& url)
	{
		std::string low = lower(url.substr(0, 8));
		size_t host = startsWith(low, "http://") ? 7 : startsWith(low, "https://") ? 8 : 0;
		if (!host) return url.find("://") == std::string::npos ? S::BadNotUrl : S::BadScheme;
		for (unsigned char c : url) if (c <= ' ' || c == 0x7F) return S::BadSpace;
		size_t end = url.find_first_of("/?#", host);
		std::string h = url.substr(host, end == std::string::npos ? std::string::npos : end - host);
		size_t at = h.rfind('@');
		if (at != std::string::npos) h = h.substr(at + 1);
		if (h.empty() || h[0] == ':') return S::BadHost;
		return S::None;
	}

	std::string channelId(Kind kind, const std::string& tvgId, const std::string& url)
	{
		std::string p = kind == Kind::TV ? "tv:" : "radio:";
		if (!tvgId.empty()) return p + tvgId;
		uint64_t h = 14695981039346656037ull;	// FNV-1a. 주소 자체는 상태 파일이나 기록에 남기지 않는다
		for (unsigned char c : url) { h ^= c; h *= 1099511628211ull; }
		char hex[24];
		snprintf(hex, sizeof hex, "#%016llx", (unsigned long long)h);
		return p + hex;
	}

	namespace
	{
		struct Info { bool set = false; int line = 0; std::string id, group, name, referrer, agent; bool badText = false; };

		// 방송 서버에 그대로 보내는 값이라, 요청을 망가뜨릴 수 있는 글자가 있으면 쓰지 않는다
		std::string header(const std::string& s)
		{
			for (unsigned char c : s) if (c < ' ' || c > 0x7E) return "";
			return s.size() > 500 ? "" : s;
		}

		// #EXTINF:-1 key="값" key=값,이름. 따옴표 밖의 첫 쉼표 뒤가 이름이고, 이름의 쉼표는 그대로 둔다
		Info parseExtinf(const std::string& body, int line)
		{
			Info info;
			info.set = true;
			info.line = line;
			bool quoted = false;
			size_t comma = std::string::npos;
			for (size_t i = 0; i < body.size(); i++)
			{
				if (body[i] == '"') quoted = !quoted;
				else if (body[i] == ',' && !quoted) { comma = i; break; }
			}
			// 따옴표가 닫히지 않은 줄: 마지막 쉼표를 이름의 시작으로 본다
			if (comma == std::string::npos && quoted) comma = body.rfind(',');
			std::string attrs = body.substr(0, comma);
			if (comma != std::string::npos) info.name = trim(body.substr(comma + 1));
			for (size_t i = 0; i < attrs.size();)
			{
				size_t eq = attrs.find('=', i);
				if (eq == std::string::npos) break;
				size_t k = eq;
				while (k > i && (unsigned char)attrs[k - 1] > ' ') k--;
				std::string key = lower(attrs.substr(k, eq - k)), val;
				i = eq + 1;
				if (i < attrs.size() && attrs[i] == '"')
				{
					size_t q = attrs.find('"', i + 1);
					val = attrs.substr(i + 1, q == std::string::npos ? std::string::npos : q - i - 1);
					i = q == std::string::npos ? attrs.size() : q + 1;
				}
				else
				{
					size_t e = i;
					while (e < attrs.size() && (unsigned char)attrs[e] > ' ') e++;
					val = attrs.substr(i, e - i);
					i = e;
				}
				val = trim(val);
				if (key == "tvg-id") info.id = val;
				else if (key == "group-title") info.group = val;
				else if (key == "tvg-name" && info.name.empty()) info.name = val;
				else if (key == "http-referrer") info.referrer = header(val);
				else if (key == "http-user-agent") info.agent = header(val);
			}
			if (!validUtf8(body))
			{
				info.badText = true;
				if (!validUtf8(info.name)) info.name.clear();
				if (!validUtf8(info.group)) info.group.clear();
				if (!validUtf8(info.id)) info.id.clear();
			}
			return info;
		}
	}

	ParseResult parseM3u(const std::string& text, Kind kind, const std::string& file, bool playable)
	{
		ParseResult r;
		std::unordered_set<std::string> seen;
		Info info;
		std::string extgrp, referrer, agent, uuid;
		int desc = 0;		// 앞 주소 뒤에 처음 나온 설명 줄. 주소 없이 남은 설명도 그다음 채널에 묶어야 지울 때 엉뚱한 채널에 붙지 않는다
		auto issue = [&](int line, S why, bool dup = false) {
			r.issues.push_back({file, line, why, dup});
			(dup ? r.duplicates : r.errors)++;
		};
		size_t pos = startsWith(text, "\xEF\xBB\xBF") ? 3 : 0;
		int line = 0;
		while (pos < text.size())
		{
			size_t e = text.find_first_of("\r\n", pos);
			std::string s = trim(text.substr(pos, e == std::string::npos ? std::string::npos : e - pos));
			line++;
			pos = e == std::string::npos ? text.size() : e + (text[e] == '\r' && e + 1 < text.size() && text[e + 1] == '\n' ? 2 : 1);
			if (s.empty()) continue;
			if (s[0] == '#')
			{
				std::string up = lower(s.substr(0, 24));
				if (startsWith(up, "#extinf:"))
				{
					if (info.set) issue(info.line, S::BadNoUrl);
					if (!desc) desc = line;
					info = parseExtinf(s.substr(8), line);
				}
				else if (startsWith(up, "#extgrp:"))
				{
					extgrp = trim(s.substr(8));
					if (!validUtf8(extgrp)) extgrp.clear();
					if (!desc) desc = line;
				}
				else if (startsWith(up, "#extvlcopt:"))
				{
					size_t eq = s.find('=');
					std::string key = eq == std::string::npos ? "" : lower(trim(s.substr(11, eq - 11)));
					if (key == "http-referrer") referrer = header(trim(s.substr(eq + 1)));
					else if (key == "http-user-agent") agent = header(trim(s.substr(eq + 1)));
					if (!desc) desc = line;
				}
				else if (startsWith(up, "#radiobrowseruuid:"))
				{
					// Radio Browser가 방송국마다 붙인 번호. 방송 주소가 바뀌어도 그대로여서 ID로 쓴다
					uuid = trim(s.substr(18));
					if (uuid.size() != 36 || uuid.find_first_not_of("0123456789abcdefABCDEF-") != std::string::npos) uuid.clear();
					if (!desc) desc = line;
				}
				else if (startsWith(up, "#ext-x-targetduration") || startsWith(up, "#ext-x-stream-inf"))
				{
					// 방송 자체의 HLS 재생목록을 채널 파일로 넣은 경우. 조각을 채널로 펼치지 않는다
					r = ParseResult();
					r.issues.push_back({file, line, S::BadHls, false});
					r.errors = 1;
					r.failed = true;
					return r;
				}
				continue;
			}
			Info cur = info;
			info = Info();
			if (cur.id.empty()) cur.id = uuid;
			std::string grp = extgrp, ref = referrer, ua = agent;
			int from = desc ? desc : line;
			extgrp.clear();
			referrer.clear();
			agent.clear();
			uuid.clear();
			desc = 0;
			S bad = playable && isVideoPage(s) ? S::BadScheme : urlProblem(s);
			if (bad != S::None) { issue(line, bad); continue; }
			Channel c;
			c.kind = kind;
			c.url = s;
			c.id = channelId(kind, cur.id, s);
			c.file = file;
			c.line = line;
			c.from = from;
			if (!seen.insert(c.id).second)
			{
				issue(line, S::BadDuplicate, true);
				continue;
			}
			if (cur.badText) issue(cur.line, S::BadUtf8);
			c.name = cur.name;
			c.group = !cur.group.empty() ? cur.group : grp;
			c.land = countryOf(cur.id);
			if (c.group == "Undefined" && !c.land.empty()) c.group.clear();	// iptv-org가 분류하지 않은 채널
			c.referrer = !ref.empty() ? ref : cur.referrer;
			c.agent = !ua.empty() ? ua : cur.agent;
			c.number = (int)r.channels.size() + 1;
			r.channels.push_back(std::move(c));
		}
		if (info.set) issue(info.line, S::BadNoUrl);
		r.failed = r.channels.empty() && r.errors > 0;
		return r;
	}

	std::string m3uEntry(Channel& c)
	{
		auto clean = [](std::string s, bool quoted) {
			for (char& ch : s)
			{
				if ((unsigned char)ch < ' ' || ch == 0x7F) ch = ' ';
				else if (quoted && ch == '"') ch = '\'';
			}
			return trim(s);
		};
		std::string prefix = c.kind == Kind::TV ? "tv:" : "radio:", tvg;
		if (c.id != channelId(c.kind, "", c.url) && startsWith(c.id, prefix.c_str())) tvg = clean(c.id.substr(prefix.size()), true);
		c.name = clean(c.name, false);
		c.group = clean(c.group, true);
		c.id = channelId(c.kind, tvg, c.url);
		std::string s = "#EXTINF:-1";
		if (!tvg.empty()) s += " tvg-id=\"" + tvg + "\"";
		if (!c.group.empty()) s += " group-title=\"" + c.group + "\"";
		s += "," + c.name + "\n";
		if (!c.referrer.empty()) s += "#EXTVLCOPT:http-referrer=" + c.referrer + "\n";
		if (!c.agent.empty()) s += "#EXTVLCOPT:http-user-agent=" + c.agent + "\n";
		return s + c.url + "\n";
	}

	std::string editEntries(std::string text, Kind kind, const std::unordered_map<std::string, std::string>& edits)
	{
		for (bool again = true; again;)
		{
			ParseResult p = parseM3u(text, kind, "");
			std::string out;
			size_t pos = 0, k = 0;
			bool dropped = false;
			for (int line = 1; pos < text.size(); line++)
			{
				size_t e = text.find_first_of("\r\n", pos);		// parseM3u와 같은 방법으로 센다
				size_t next = e == std::string::npos ? text.size() : e + (text[e] == '\r' && e + 1 < text.size() && text[e + 1] == '\n' ? 2 : 1);
				while (k < p.channels.size() && p.channels[k].line < line) k++;
				auto it = k < p.channels.size() && p.channels[k].from <= line ? edits.find(p.channels[k].id) : edits.end();
				if (it == edits.end()) out.append(text, pos, next - pos);
				else if (p.channels[k].line == line)
				{
					out += it->second;
					if (it->second.empty()) dropped = true;
				}
				pos = next;
			}
			text = std::move(out);
			// 손으로 고친 파일에 같은 채널이 둘 있으면, 앞의 것을 뺐을 때 뒤의 것이 되살아난다
			again = dropped && p.duplicates > 0;
		}
		return text;
	}
}
