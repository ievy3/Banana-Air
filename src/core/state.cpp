#include "state.h"
#include "json.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ba
{
	static const char* tabKeys[TabCount] = {"tv", "radio", "favorites", "recent"};

	const char* themeKey(ThemeId t)
	{
		static const char* const keys[ThemeCount] = {"night", "dial", "wave", "black", "white"};
		return keys[(int)t];
	}

	static int tabFromKey(const std::string& k, int def)
	{
		for (int i = 0; i < TabCount; i++) if (k == tabKeys[i]) return i;
		return def;
	}

	std::string State::toJson() const
	{
		auto list = [](const std::vector<std::string>& v) { Json a = Json::array(); for (auto& s : v) a.a.push_back(s); return a; };
		Json t = Json::object();
		for (int i = 0; i < TabCount; i++)
			t.set(tabKeys[i], Json::object().set("id", tabs[i].id).set("index", tabs[i].index).set("group", tabs[i].group));
		Json j = Json::object();
		j.set("version", 1).set("favorites", list(favorites)).set("recent", list(recent)).set("last", last);
		j.set("tab", tabKeys[(int)tab]).set("tabs", t);
		j.set("settings", Json::object().set("language", langKey(lang)).set("startTab", startTab < 0 ? "last" : tabKeys[startTab]).set("waves", waves).set("fill", fill).set("visuals", visuals).set("visualFull", visualFull).set("updates", updates).set("volume", volume).set("menuSounds", menuSounds).set("theme", themeKey(theme)).set("systemAccent", systemAccent));
		if (!speaker.id.empty())
			j.set("airplay", Json::object().set("on", cast).set("id", speaker.id).set("name", speaker.name).set("host", speaker.host).set("port", speaker.port).set("txt", speaker.txt));
		return j.dump() + "\n";
	}

	bool State::fromJson(const std::string& text, State& out)
	{
		Json j;
		if (!Json::parse(text, j) || j.type != Json::Object || j["version"].num(0) != 1) return false;
		State s;
		auto list = [](const Json& a, size_t max) {
			std::vector<std::string> v;
			for (auto& x : a.a)
				if (x.type == Json::String && !x.s.empty() && v.size() < max && std::find(v.begin(), v.end(), x.s) == v.end()) v.push_back(x.s);
			return v;
		};
		s.favorites = list(j["favorites"], 100000);
		s.recent = list(j["recent"], RecentMax);
		s.last = j["last"].str();
		s.tab = (Tab)tabFromKey(j["tab"].str(), 0);
		for (int i = 0; i < TabCount; i++)
		{
			const Json& t = j["tabs"][tabKeys[i]];
			s.tabs[i].id = t["id"].str();
			s.tabs[i].index = std::max(0, t["index"].num(0));
			s.tabs[i].group = t["group"].str();
		}
		const Json& set = j["settings"];
		s.lang = langFromKey(set["language"].str());
		// 0.0.1은 언어 설정이 없었고, 그룹이 없는 채널을 '기타'라는 이름으로 저장했다
		if (set["language"].str().empty())
			for (auto& t : s.tabs) if (t.group == "기타") t.group = NoGroup;
		s.startTab = tabFromKey(set["startTab"].str(), -1);
		s.waves = set["waves"].boolean(true);
		s.systemAccent = set["systemAccent"].boolean(true);
		s.fill = set["fill"].boolean(false);
		s.visuals = set["visuals"].boolean(true);
		s.visualFull = set["visualFull"].boolean(false);
		s.updates = set["updates"].boolean(true);
		s.volume = std::min(100, std::max(0, set["volume"].num(60)));
		s.menuSounds = std::min(100, std::max(0, set["menuSounds"].num(60)));
		for (int i = 0; i < ThemeCount; i++) if (set["theme"].str() == themeKey((ThemeId)i)) s.theme = (ThemeId)i;	// 모르는 값은 기본 테마
		const Json& air = j["airplay"];
		Receiver r;
		r.id = air["id"].str();
		r.name = air["name"].str();
		r.host = air["host"].str();
		r.txt = air["txt"].str();
		r.port = air["port"].num(0);
		if (!r.id.empty() && !r.name.empty() && validHost(r.host) && r.port > 0 && r.port < 65536) { s.speaker = r; s.cast = air["on"].boolean(false); }
		out = s;
		return true;
	}

	ReadResult readFile(const std::string& path, std::string& out, size_t limit)
	{
		out.clear();
		int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
		if (fd < 0) return errno == ENOENT ? ReadResult::Missing : ReadResult::Failed;
		char buf[65536];
		ssize_t n;
		while ((n = read(fd, buf, sizeof buf)) != 0)
		{
			if (n < 0 && errno == EINTR) continue;
			if (n < 0 || out.size() + n > limit) { close(fd); out.clear(); return ReadResult::Failed; }
			out.append(buf, n);
		}
		close(fd);
		return ReadResult::Ok;
	}

	bool Storage::prepare()
	{
		for (size_t i = 1; i <= dir.size(); i++)
			if (i == dir.size() || dir[i] == '/') mkdir(dir.substr(0, i).c_str(), 0755);
		return access(dir.c_str(), W_OK) == 0;
	}

	State Storage::loadState(bool& fresh, bool& damaged)
	{
		State s;
		std::string text;
		fresh = damaged = false;
		ReadResult r = readFile(path("state.json"), text);
		if (r == ReadResult::Missing) { fresh = true; return s; }
		if (r == ReadResult::Ok && State::fromJson(text, s)) return s;
		damaged = true;
		if (r == ReadResult::Ok) keepBroken("state.json");
		return State();
	}

	void Storage::keepBroken(const char* name) const
	{
		std::string from = path(name), stem = from.substr(0, from.rfind('.'));
		for (int i = 1; i < 100; i++)
		{
			std::string keep = stem + ".broken-" + std::to_string(i) + ".json";
			if (access(keep.c_str(), F_OK) == 0) continue;
			rename(from.c_str(), keep.c_str());
			break;
		}
	}

	bool Storage::write(const std::string& name, const std::string& text) const
	{
		std::string tmp = path(name) + ".tmp";
		int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
		if (fd < 0) return false;
		size_t done = 0;
		while (done < text.size())
		{
			ssize_t n = ::write(fd, text.data() + done, text.size() - done);
			if (n < 0 && errno == EINTR) continue;
			if (n <= 0) break;
			done += n;
		}
		bool ok = done == text.size() && fsync(fd) == 0;
		ok = close(fd) == 0 && ok;
		if (ok) ok = rename(tmp.c_str(), path(name).c_str()) == 0;
		if (!ok) unlink(tmp.c_str());
		return ok;
	}
}
