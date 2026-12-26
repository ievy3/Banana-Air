#include "app.h"
#include "countries.h"
#include "text.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <map>
#include <unistd.h>
#include <unordered_set>

namespace ba
{
	static constexpr int64_t SeekSpeaker = 15000, LookPatience = 5000;

	App::App(IPlayer& p, Storage& s, IFetcher* f, IUpdater* u, IOutputs* o, IBluetooth* b) : storage(s), player(p), fetcher(f), updater(u), outputs(o), blue(b), pb(p)
	{
		pb.onStarted = [this](const Channel& c) {
			auto& r = st.recent;
			r.erase(std::remove(r.begin(), r.end(), c.id), r.end());
			r.insert(r.begin(), c.id);
			if (r.size() > RecentMax) r.resize(RecentMax);
			st.last = c.id;
			playStart = lastTick;
			rebuild();
			dirty(lastTick);
		};
		pb.onError = [this](const Channel& c, Err e, bool retrying) {
			if (!retrying) off = PanelsOff::None;	// 끝난 방송의 안내는 보여야 한다
			// 목록의 주소를 채널 하나로 넣어 두었다. 목록으로 받아서 그 채널과 바꾼다
			if (e == Err::List && importList(c.kind, listAddress(c.url), c.name, lastTick)) coming.from = c.id;
			rev++;
		};
	}

	const Channel* App::find(const std::string& id) const
	{
		auto it = byId.find(id);
		return it == byId.end() ? nullptr : &all[it->second];
	}

	bool App::favorite(const std::string& id) const
	{
		return std::find(st.favorites.begin(), st.favorites.end(), id) != st.favorites.end();
	}

	void App::say(const std::string& s, int64_t now, int ms)
	{
		toastText = s;
		toastUntil = now + ms;
		rev++;
	}

	// ---- 목록

	void App::start(int64_t now)
	{
		lastTick = now;
		canWrite = storage.prepare();
		bool fresh, damaged;
		st = storage.loadState(fresh, damaged);
		setLang(st.lang);
		player.setVolume(st.volume);
		if (canCast() && st.cast) { outputs->choose(&st.speaker, false); seekUntil = now + SeekSpeaker; }
		if (st.startTab >= 0) st.tab = (Tab)st.startTab;
		loadLists();
		reload(now, true);
		bool tv = false, radio = false;
		for (auto& c : all) (c.kind == Kind::TV ? tv : radio) = true;
		if (fresh || damaged) st.tab = !tv && radio ? Tab::Radio : Tab::TV;
		if (const Channel* c = find(st.last))
		{
			// 마지막 방송을 보여만 준다. 소리는 사용자가 A를 누를 때 난다
			std::vector<std::string> order;
			for (auto& x : all) if (x.kind == c->kind) order.push_back(x.id);
			pb.restore(*c, order);
			orderAll = true;
			orderN = -1;
		}
		if (updater && updater->usable())
		{
			news.version = updater->waiting();
			upd = news.version.empty() ? Upd::Idle : Upd::Ready;
			if (upd == Upd::Idle && st.updates && lookAtStart) lookAt = now + 6000;	// 화면이 뜨고 Wi-Fi가 붙은 뒤에
		}
		if (damaged) say(tr(S::DamagedState), now, 4000);
		else if (!canWrite) say(tr(S::NotWritable), now, 4000);
	}

	namespace
	{
		struct Source { const char* file; Kind kind; bool phone; };
		constexpr Source sources[] = {{"tv.m3u", Kind::TV, false}, {"phone-tv.m3u", Kind::TV, true}, {"radio.m3u", Kind::Radio, false}, {"phone-radio.m3u", Kind::Radio, true}};
		constexpr const char* NewList = "list-new.m3u";		// 받는 중인 목록. 다 받으면 제 이름으로 바꾼다

		// 그룹이나 나라로 거르기. 빈 값이면 모두
		struct Filter
		{
			explicit Filter(const std::string& key) : all(key.empty()), land(isCountryGroup(key)), want(land ? key.substr(1) : groupLabel(key)) {}
			bool operator()(const Channel& c) const { return all || (land ? c.land == want : c.inGroup(want)); }
			bool all, land;
			std::string want;
		};

		void unique(std::vector<std::string>& v)
		{
			std::unordered_set<std::string> seen;
			v.erase(std::remove_if(v.begin(), v.end(), [&](const std::string& id) { return !seen.insert(id).second; }), v.end());
		}

		// "Canale 7 (480p) [Not 24/7]" -> "canale7". A plus sign stays: Inter+ is not Inter
		std::string plainName(const std::string& name)
		{
			std::string s;
			for (size_t i = 0; i < name.size(); i++)
			{
				const char c = name[i];
				size_t end = c == '[' ? name.find(']', i) : c == '(' ? name.find(')', i) : std::string::npos;
				if (c == '(' && end != std::string::npos)		// only the picture size. "(Bari)" may tell two stations apart
				{
					size_t n = i + 1;
					while (n < end && name[n] >= '0' && name[n] <= '9') n++;
					if (n == i + 1 || n + 1 != end || (name[n] != 'p' && name[n] != 'i')) end = std::string::npos;
				}
				if (end != std::string::npos) { i = end; continue; }
				if ((unsigned char)c >= 0x80 || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || c == '+') s += c;
				else if (c >= 'A' && c <= 'Z') s += (char)(c + 32);
			}
			return s;
		}

		// Finds a channel that an earlier list already has: the same address, the same ID, or, when one of the two has no ID, the same name
		// in the same country. iptv-org writes the feed after the ID ("YTN.kr@SD") and other lists don't, so an ID without a feed stands
		// for all of them. Two different feeds are two channels
		class Twins
		{
		public:
			void read(const Channel& c)
			{
				size_t s = c.url.find("://"), e = c.url.size();
				while (e > s + 3 && c.url[e - 1] == '/') e--;
				address = (c.kind == Kind::TV ? "t" : "r") + c.url.substr(s + 3, e - s - 3);
				feed = !countryOf(c.id).empty();
				station = c.id.find(":#") != std::string::npos ? "" : lower(feed ? c.id.substr(0, c.id.rfind('@')) : c.id);
				station.erase(std::remove(station.begin(), station.end(), '.'), station.end());		// "Canale.5.it" and "Canale5.it"
				name = c.land.empty() ? "" : plainName(c.name);
				if (!name.empty()) name = address[0] + c.land + name;
			}

			int find(int start) const	// only in the lists before the one that starts there
			{
				auto a = byAddress.find(address);
				if (a != byAddress.end() && a->second < start) return a->second;
				auto look = [start](const Index& in, const std::string& key) {
					auto it = key.empty() ? in.end() : in.find(key);
					return it != in.end() && it->second < start ? it->second : -1;
				};
				int at = look(feed ? whole : any, station);
				return at >= 0 ? at : look(station.empty() ? named : nameless, name);
			}

			void add(int at)
			{
				byAddress.emplace(address, at);
				if (!name.empty()) named.emplace(name, at);
				if (!name.empty() && station.empty()) nameless.emplace(name, at);
				if (!station.empty()) any.emplace(station, at);
				if (!station.empty() && !feed) whole.emplace(station, at);
			}

		private:
			using Index = std::unordered_map<std::string, int>;
			std::string address, station, name;
			bool feed = false;
			Index byAddress, any, whole, named, nameless;		// whole: IDs without a feed. nameless: names of channels without an ID
		};

		void spare(Channel& kept, const Channel& c)
		{
			constexpr size_t MaxSpare = 3;
			if (kept.spare.size() >= MaxSpare || c.url == kept.url) return;
			for (auto& w : kept.spare) if (w.url == c.url) return;
			kept.spare.push_back({c.url, c.referrer, c.agent});
		}

		void belong(ParseResult& p, const LinkedList& l)
		{
			const std::string land = l.land();
			const bool free = isFreeTv(l.url);
			for (auto& c : p.channels)
			{
				if (free) tidyFreeTv(c);
				c.list = l.id;
				c.file = l.file();
				if (c.land.empty()) c.land = land;		// Radio Browser의 목록에는 나라가 적혀 있지 않다
			}
			p.issues.clear();
		}
	}

	void App::loadLists()
	{
		std::string text;
		links.clear();
		linked.clear();
		ReadResult r = readFile(storage.path("lists.json"), text);
		if (r == ReadResult::Ok && !readLists(text, links)) storage.keepBroken("lists.json");
		for (auto& l : links)
		{
			linked.emplace_back();
			if (readFile(storage.path(l.file()), text, MaxListBytes) == ReadResult::Ok) linked.back() = parseM3u(text, l.kind, "", true);
			belong(linked.back(), l);
		}
	}

	// 사용자의 파일만 다시 읽는다. 주소로 받은 목록은 앱만 쓰므로 바뀌지 않았다
	void App::reload(int64_t now, bool first)
	{
		ParseResult next[Files];
		bool had = false;
		for (auto& p : parts) had |= !p.channels.empty();
		int missing = 0, dup = 0, err = 0;
		std::string failed;
		for (int i = 0; i < Files; i++)
		{
			std::string text;
			const char* file = sources[i].file;
			ReadResult r = readFile(storage.path(file), text);
			if (r == ReadResult::Missing) { missing++; continue; }
			if (r == ReadResult::Failed)
			{
				next[i].issues.push_back({file, 0, S::BadFile, false});
				next[i].errors = 1;
				next[i].failed = true;
			}
			else next[i] = parseM3u(text, sources[i].kind, file);
			// 채널이 남지 않은 휴대폰 파일은 없는 것과 같다. 사용자의 파일을 다시 읽는 데 걸림돌이 되지 않게 한다
			if (sources[i].phone && r == ReadResult::Ok && next[i].channels.empty()) missing++;
			else if (next[i].failed) failed = file;
			dup += next[i].duplicates;
			err += next[i].errors;
		}
		problems.clear();
		for (auto& p : next) problems.insert(problems.end(), p.issues.begin(), p.issues.end());
		// 새 결과가 온전할 때만 바꾼다. 처음 읽을 때는 읽을 수 있는 쪽이라도 쓴다
		if (!first && had && (!failed.empty() || missing == Files))
		{
			say(missing == Files ? tr(S::KeepNoFile) : tr(S::KeepBadFile, failed), now, 4000);
			heard = Cue::No;
			return;
		}
		for (int i = 0; i < Files; i++) parts[i] = std::move(next[i]);
		adopt(first);
		int count[2] = {};
		for (auto& c : all) count[(int)c.kind]++;
		std::string msg = tr(dup || err ? S::LoadedShort : S::Loaded, std::to_string(count[0]), std::to_string(count[1]));
		if (dup) msg += " · " + tr(S::Duplicates, dup);
		if (err) msg += " · " + tr(S::Errors, err);
		if (all.empty()) msg = tr(S::NoReadable);
		heard = all.empty() ? Cue::No : Cue::Ok;
		if (!first || ((dup || err) && !all.empty())) say(msg, now, 4000);
		rev++;
	}

	void App::adopt(bool first)
	{
		if (!first) remember();
		touching = dragging = false;		// 누르고 있던 행이 다른 채널로 바뀔 수 있다
		pressTarget = 0;
		velocity = 0;
		bool was = !all.empty();
		int count[2] = {};
		all.clear();
		byId.clear();
		auto before = std::move(same);
		same.clear();
		hidden.assign(linked.size(), 0);
		std::vector<const ParseResult*> sheets;		// 사용자가 적은 것이 받은 목록보다 앞선다
		for (auto& p : parts) sheets.push_back(&p);
		for (auto& p : linked) sheets.push_back(&p);
		size_t total = 0, used = 0;
		for (auto* p : sheets) { total += p->channels.size(); used += !p->channels.empty(); }
		all.reserve(total);
		byId.reserve(total);
		Twins twins;
		for (size_t s = 0; s < sheets.size(); s++)
		{
			const int start = (int)all.size();
			for (auto& c : sheets[s]->channels)
			{
				// 휴대폰에서 넣은 뒤 tv.m3u에도 적은 채널은 앞의 것만 쓴다
				auto it = byId.find(c.id);
				int twin = it != byId.end() ? it->second : -1;
				if (used > 1)
				{
					twins.read(c);
					if (twin < 0 && c.list) twin = twins.find(start);
				}
				if (twin >= 0)
				{
					Channel& kept = all[twin];
					if (kept.land.empty()) kept.land = c.land;		// 나라는 뒤의 목록에만 적혀 있기도 하다
					if (kept.id != c.id) same.emplace(c.id, kept.id);
					if (c.list) { hidden[s - Files]++; spare(kept, c); }
					continue;
				}
				if (used > 1) twins.add((int)all.size());
				byId.emplace(c.id, (int)all.size());
				all.push_back(c);
				all.back().number = ++count[(int)c.kind];
			}
		}
		// 처음 읽거나 빈 상태에서 채널이 생겼을 때, 한쪽 목록만 있으면 그 탭을 연다
		if (first || !was)
		{
			if (st.tab == Tab::TV && !count[0] && count[1]) st.tab = Tab::Radio;
			else if (st.tab == Tab::Radio && !count[1] && count[0]) st.tab = Tab::TV;
		}
		if (first) renameSaved();
		follow(before);
		// 나오고 있는 방송은 끊지 않고, 다시 연결할 때 새 주소를 쓰게 한다
		if (const Channel* c = pb.hasChannel() ? find(pb.channel().id) : nullptr) pb.update(*c);
		rebuild();
		rev++;
	}

	int App::hiddenIn(int id) const
	{
		for (size_t i = 0; i < links.size() && i < hidden.size(); i++) if (links[i].id == id) return hidden[i];
		return 0;
	}

	// A favorite may point to a channel that is now hidden behind another list's copy, or to one that was shown until its list was deleted
	void App::follow(const std::unordered_map<std::string, std::string>& was)
	{
		if (same.empty() && was.empty()) return;
		std::unordered_map<std::string, std::string> back;
		for (auto& w : was) if (!find(w.second) && find(w.first)) back.emplace(w.second, w.first);
		auto move = [&](std::string& id) {
			if (id.empty() || find(id)) return false;
			auto a = same.find(id);
			if (a != same.end()) { id = a->second; return true; }
			auto b = back.find(id);
			if (b == back.end()) return false;
			id = b->second;
			return true;
		};
		for (auto* v : {&st.favorites, &st.recent})
		{
			bool moved = false;
			for (auto& id : *v) moved |= move(id);
			if (moved) unique(*v);
		}
		for (auto& t : st.tabs) move(t.id);
		move(st.last);
	}

	// 0.0.15까지는 Radio Browser의 번호를 읽지 않고 주소로 ID를 만들었다. 그렇게 저장해 둔 것을 같은 주소의 채널로 잇는다
	void App::renameSaved()
	{
		std::vector<std::string*> old;
		auto look = [&](std::string& id) { if (id.find(":#") != std::string::npos && !find(id)) old.push_back(&id); };
		for (auto* v : {&st.favorites, &st.recent}) for (auto& id : *v) look(id);
		for (auto& t : st.tabs) look(t.id);
		look(st.last);
		if (old.empty()) return;
		std::unordered_map<std::string, std::string> ids;
		for (auto& c : all) ids.emplace(channelId(c.kind, "", c.url), c.id);
		for (auto* id : old)
		{
			auto it = ids.find(*id);
			if (it != ids.end()) *id = it->second;
		}
		unique(st.favorites);
		unique(st.recent);
	}

	// ---- 휴대폰에서 넣은 채널

	bool App::isAdded(const Channel& c) const
	{
		const Channel* f = find(c.id);
		for (auto& s : sources) if (f && s.phone && f->file == s.file) return true;
		return false;
	}

	bool App::savePhone(int file, const std::string& text)
	{
		if (!storage.write(sources[file].file, text)) return false;
		parts[file] = parseM3u(text, sources[file].kind, sources[file].file);
		return true;
	}

	App::Added App::addChannels(std::vector<Channel> list, int64_t now)
	{
		constexpr size_t MaxFile = 5 << 20;		// 채널 수만 개. 넣을 때마다 다시 쓰므로 더 크면 화면이 멈춘다
		Added r;
		std::string add[Files], first;
		std::unordered_map<std::string, std::string> edit[Files], urls, seen;
		for (auto& c : all) urls.emplace(channelId(c.kind, "", c.url), c.id);
		std::unordered_set<std::string> named;
		for (auto& c : list) { m3uEntry(c); named.insert(c.id); }
		auto known = [](std::vector<std::string>& names, const Channel& c) { if (names.size() < 5) names.push_back(c.label()); };
		for (auto& c : list)
		{
			std::string entry = m3uEntry(c);
			const Channel* old = find(c.id);
			if (!old)
			{
				// tvg-id가 달라도 주소가 같으면 같은 채널이다. 다만 새 목록에 따로 적힌 채널끼리는 주소가 같아도 다른 채널로 둔다
				auto it = urls.find(channelId(c.kind, "", c.url));
				if (it != urls.end() && !named.count(it->second) && !seen.count(it->second)) old = find(it->second);
			}
			if (old) c.id = old->id;
			if (!seen.emplace(c.id, "").second) { r.same++; continue; }
			int file = 0;
			while (!sources[file].phone || sources[file].kind != c.kind) file++;
			if (old)
			{
				// 비워 둔 이름과 그룹은 전의 것을 둔다
				if (c.name.empty()) c.name = old->name;
				if (c.group.empty()) c.group = old->group;
				if (c.url == old->url && c.referrer.empty()) c.referrer = old->referrer;
				if (c.url == old->url && c.agent.empty()) c.agent = old->agent;
			}
			// 받은 목록에만 있는 채널은 사용자의 것으로 따로 적는다. 그 목록을 지워도 남고, 주소도 사용자가 준 것을 쓴다
			if (!old) { add[file] += entry; r.added++; }
			else if (old->list) { add[file] += m3uEntry(c); r.added++; }
			else
			{
				// 휴대폰에서 넣은 채널은 새 주소와 이름으로 바꾼다
				if (!isAdded(*old) && c.url != old->url) { r.kept++; r.keptFile = sourceName(*old); known(r.keptNames, *old); continue; }
				if (!isAdded(*old) || (c.url == old->url && c.name == old->name && c.group == old->group && c.referrer == old->referrer && c.agent == old->agent)) { r.same++; known(r.names, *old); continue; }
				edit[file][c.id] = m3uEntry(c);
				r.updated++;
			}
			if (first.empty()) first = c.id;
		}
		if (first.empty()) return r;
		for (int i = 0; i < Files; i++)
		{
			if (add[i].empty() && edit[i].empty()) continue;
			// 그사이 사용자가 고쳤을 수 있으므로 지금 파일에서 시작한다
			std::string text;
			ReadResult got = readFile(storage.path(sources[i].file), text);
			size_t was = text.size();
			if (!edit[i].empty()) text = editEntries(std::move(text), sources[i].kind, edit[i]);
			if (text.empty()) text = "#EXTM3U\n";
			else if (text.back() != '\n') text += '\n';
			text += add[i];
			if (got == ReadResult::Failed) r.error = S::PhoneCantSave;
			else if (text.size() > MaxFile && text.size() > was) r.error = S::PhoneFull;
			else if (!savePhone(i, text)) r.error = S::PhoneCantSave;
		}
		if (r.error != S::None)
		{
			say(tr(r.error), now, 4000);
			r.added = r.updated = 0;
			return r;
		}
		adopt(false);
		phoneNew.push_back(first);
		const Channel* c = find(first);
		std::string name = c ? c->label() : "";
		say(r.added + r.updated == 1 ? tr(r.added ? S::PhoneAdded : S::PhoneUpdated, name) : !r.updated ? tr(S::PhoneAddedN, r.added) :
			(r.added ? tr(S::PhoneAddedN, r.added) + " · " : "") + tr(S::PhoneUpdatedN, r.updated), now, 4000);
		dirty(now);
		return r;
	}

	bool App::deleteAdded(std::string id, int64_t now)
	{
		const Channel* c = find(id);
		if (!c || !isAdded(*c)) return false;
		std::string name = c->label();
		if (!takeOut(id)) { say(tr(S::PhoneCantSave), now, 4000); return false; }
		adopt(false);
		if (all.empty()) pb.stop();		// 빈 화면에는 정지 버튼이 없다
		say(tr(S::PhoneDeleted, name), now);
		dirty(now);
		return true;
	}

	bool App::takeOut(const std::string& id)
	{
		const Channel* c = find(id);
		std::string text;
		int file = 0;
		while (c->file != sources[file].file) file++;
		if (readFile(storage.path(sources[file].file), text) != ReadResult::Ok) return false;
		if (!savePhone(file, editEntries(text, sources[file].kind, {{id, ""}}))) return false;
		for (auto* v : {&st.favorites, &st.recent}) v->erase(std::remove(v->begin(), v->end(), id), v->end());
		return true;
	}

	bool App::clearAdded(int64_t now)
	{
		std::vector<std::string> gone;
		for (auto& c : all) if (isAdded(c)) gone.push_back(c.id);
		for (int i = 0; i < Files; i++)
			if (sources[i].phone && !parts[i].channels.empty() && !savePhone(i, "#EXTM3U\n")) { adopt(false); say(tr(S::PhoneCantSave), now, 4000); return false; }
		adopt(false);
		for (auto* v : {&st.favorites, &st.recent})
			v->erase(std::remove_if(v->begin(), v->end(), [&](const std::string& id) { return !find(id) && std::find(gone.begin(), gone.end(), id) != gone.end(); }), v->end());
		rebuild();
		if (all.empty()) pb.stop();
		say(tr(S::PhoneCleared), now);
		dirty(now);
		return true;
	}

	// ---- 주소로 받은 목록

	int App::listSize(int id) const
	{
		for (size_t i = 0; i < links.size(); i++) if (links[i].id == id) return (int)linked[i].channels.size();
		return 0;
	}

	const LinkedList* App::picked() const
	{
		for (auto& l : links) if (l.id == pickedList) return &l;
		return coming.on && !pickedList ? &coming.list : nullptr;
	}

	std::string App::sourceName(const Channel& c) const
	{
		for (auto& l : links) if (c.list && l.id == c.list) return l.label();
		return c.file;
	}

	std::string App::progress() const
	{
		size_t n = coming.on && fetcher ? fetcher->received() : 0;
		if (n < 1 << 20) return std::to_string(n >> 10) + " KB";
		return std::to_string(n >> 20) + "." + std::to_string((n >> 10) % 1024 * 10 / 1024) + " MB";
	}

	void App::ended(bool ok, const std::string& text, int64_t now, const std::string& brief)
	{
		arrived = {ok, text};
		say(brief.empty() ? text : brief, now, 5000);
	}

	bool App::importList(Kind kind, const std::string& url, const std::string& name, int64_t now, const Channel* one)
	{
		if (!fetcher) return false;
		LinkedList l;
		if (isIptvOrg(url) || isFreeTv(url)) kind = Kind::TV;
		else if (isRadioBrowser(url)) kind = Kind::Radio;
		if (isIptvOrg(url) || isFreeTv(url) || isRadioBrowser(url)) one = nullptr;		// 목록만 있는 곳이다. 비어 있어도 그 주소를 방송으로 넣지 않는다
		l.kind = kind;
		l.url = url;
		l.name = name;
		for (auto& x : links)
			if (x.kind == kind && x.url == url) { l.id = x.id; if (name.empty()) l.name = x.name; }
		S no = !canWrite ? S::PhoneCantSave : coming.on ? S::ListBusy : !l.id && links.size() >= MaxLists ? S::ListsFull : S::None;
		if (no != S::None) { ended(false, tr(no), now); heard = Cue::No; return false; }
		coming = Coming();
		coming.on = true;
		coming.list = l;
		if (one) { coming.single = true; coming.one = *one; }
		auto got = coming.got = std::make_shared<Got>();
		bool sure = !one;
		// 만 개가 넘는 목록을 읽고 카드에 쓰는 동안 화면이 멈추지 않게, 받은 스레드에서 한다
		fetcher->start(url, MaxListBytes, [got, kind, sure, store = storage](const std::string& text) {
			if (!sure && !isChannelList(text, kind)) return;
			got->list = parseM3u(text, kind, "", true);
			got->good = !got->list.channels.empty();
			if (got->good) got->saved = store.write(NewList, text);
		});
		coming.sayAt = now;
		rev++;
		return true;
	}

	void App::cancelImport(int64_t now)
	{
		if (!coming.on) return;
		fetcher->cancel();
		coming = Coming();
		unlink(storage.path(NewList).c_str());
		ended(false, tr(S::ListStopped), now);
	}

	void App::pollImport(int64_t now)
	{
		if (!coming.on) return;
		if (mod == Modal::Search || mod == Modal::Groups) return;	// 보고 있는 줄이 다른 채널로 바뀌지 않게, 창을 닫은 뒤에 넣는다
		IFetcher::Result r;
		if (fetcher->poll(r)) { finishImport(r, now); return; }
		if (now < coming.sayAt) return;
		coming.sayAt = now + 500;
		rev++;
		// 채널 추가 창에서는 그 줄에 나온다. 그사이에 뜬 다른 안내는 덮지 않는다
		if (mod == Modal::Add || mod == Modal::List || (!toastText.empty() && toastText != coming.said)) return;
		say(coming.said = tr(S::ListGetting, progress()), now, 1500);
	}

	void App::finishImport(const IFetcher::Result& r, int64_t now)
	{
		Coming w = std::move(coming);
		coming = Coming();
		if (toastText == w.said) toastText.clear();
		Got& g = *w.got;
		bool whole = r.err == Err::None && !r.tooBig;
		bool adding = mod == Modal::Phone || mod == Modal::Add || mod == Modal::Countries || mod == Modal::List || mod == Modal::DropList;
		if (w.single && whole && !g.good)
		{
			Added a = addChannels({w.one}, now);
			if (!adding) phoneNew.clear();		// 다른 창을 닫을 때 그 채널로 옮겨 가지 않게
			settle(now);
			bool in = a.added || a.updated;
			arrived = {in, a.error != S::None ? tr(a.error) : in ? toastText : tr(S::WebDup, a.names.empty() ? "" : a.names[0])};
			if (!in) say(arrived.text, now, 4000);
			return;
		}
		size_t at = 0;
		while (at < links.size() && links[at].id != w.list.id) at++;
		bool fresh = at == links.size();
		std::vector<LinkedList> next = links;
		if (fresh)
		{
			for (auto& l : links) w.list.id = std::max(w.list.id, l.id);
			w.list.id++;
			next.push_back(w.list);
		}
		else next[at] = w.list;
		std::string file = storage.path(w.list.file()), why;
		if (r.tooBig) why = tr(S::ListTooBig, (int)(MaxListBytes >> 20));
		else if (r.err == Err::Tls) why = tr(S::ErrTls);
		else if (r.err == Err::Denied) why = tr(S::ListDenied);
		else if (r.err == Err::NotFound || r.err == Err::BadAddress) why = tr(S::ListNotFound);
		else if (r.err != Err::None) why = tr(S::ListFailed);
		else if (!g.good) why = tr(S::ListNone);
		else if (!g.saved || rename(storage.path(NewList).c_str(), file.c_str()) != 0) why = tr(S::PhoneCantSave);
		else if (!saveLists(next)) { why = tr(S::PhoneCantSave); if (fresh) unlink(file.c_str()); }
		if (onList) onList(fresh && !why.empty() ? 0 : w.list.id, r.tooBig ? Err::Unsupported : r.err, why.empty() ? (int)g.list.channels.size() : -1);
		if (!why.empty())
		{
			unlink(storage.path(NewList).c_str());
			settle(now);
			ended(false, why, now);
			return;
		}
		int n = (int)g.list.channels.size(), broken = 0;		// broken: 글자만 읽지 못하고 넣은 채널
		for (auto& i : g.list.issues) broken += i.reason == S::BadUtf8;
		int left = g.list.errors - broken;
		std::string first = g.list.channels[0].id;
		links = std::move(next);
		if (fresh) linked.emplace_back();
		linked[at] = std::move(g.list);
		belong(linked[at], w.list);
		const Channel* was = w.from.empty() ? nullptr : find(w.from);
		if (was && isAdded(*was)) takeOut(w.from);
		adopt(false);
		auto shown = same.find(first);
		if (shown != same.end()) first = shown->second;
		std::string label = w.list.label(), brief = tr(S::ListDone, std::to_string(n), label);
		std::string report = brief;		// with everything, for the phone page. The toast has room for one of the two
		if (hidden[at])
		{
			std::string twins = tr(S::ListTwins, hidden[at]);
			report += " · " + twins;
			brief = tr(S::ListDone, std::to_string(n), twins);
		}
		if (mod == Modal::List && !pickedList) pickedList = w.list.id;
		if (!w.from.empty() && pb.hasChannel() && pb.channel().id == w.from && !pb.active())
		{
			// 재생 화면에서 기다리고 있었다면 받은 목록을 보여 준다. 그사이 다른 곳을 보고 있으면 그 자리를 지킨다
			bool waiting = scr == Screen::Player && mod == Modal::None;
			if (st.last == w.from) st.last.clear();
			pb.clear();
			orderN = -1;
			scr = Screen::List;
			if (waiting) focus(first);
		}
		if (adding && (fresh || !w.from.empty())) phoneNew.push_back(first);
		ended(true, report + (left ? " · " + tr(S::WebSkipped, left) : "") + (broken ? std::string(" · ") + tr(S::BadUtf8) : "")
			+ (linked[at].duplicates ? " · " + tr(S::WebRepeat, linked[at].duplicates) : ""), now, brief);
		dirty(now);
	}

	// 받던 목록의 줄이 없어진 뒤, 그 줄에 있던 커서와 그 목록의 창을 되돌린다
	void App::settle(int64_t now)
	{
		Cue was = heard;
		if (mod == Modal::List && !picked()) { openModal(Modal::Add, now); moveModal(lastRow()); }
		else if (mod == Modal::Add && modCur >= modalCount()) moveModal(lastRow());
		heard = was;
	}

	bool App::dropList(int id, int64_t now)
	{
		size_t at = 0;
		while (at < links.size() && links[at].id != id) at++;
		if (at == links.size()) return false;
		if (coming.on && coming.list.id == id) cancelImport(now);
		LinkedList l = links[at];
		std::vector<LinkedList> next = links;
		next.erase(next.begin() + at);
		if (!saveLists(next))
		{
			// 카드가 꽉 찼으면 목록을 먼저 지워 자리를 만든다. 그사이 꺼져도 0개인 목록으로 남아 다시 지울 수 있다
			if (unlink(storage.path(l.file()).c_str()) != 0 || !saveLists(next)) { say(tr(S::PhoneCantSave), now, 4000); return false; }
		}
		unlink(storage.path(l.file()).c_str());
		links = std::move(next);
		linked.erase(linked.begin() + at);
		adopt(false);		// 즐겨찾기의 ID는 남긴다. 같은 목록을 다시 받으면 돌아온다
		if (all.empty()) pb.stop();
		say(tr(S::ListDeleted, l.label()), now, 4000);
		dirty(now);
		return true;
	}

	void App::focus(const std::string& id)
	{
		const Channel* c = find(id);
		if (!c) return;
		int t = (int)c->kind;
		remember();
		st.tab = (Tab)t;
		if (!Filter(st.tabs[t].group)(*c)) st.tabs[t].group.clear();
		st.tabs[t].id = id;
		rebuild();
		dirty(lastTick);
	}

	void App::rebuild()
	{
		groupTab = orderN = -1;
		for (int t = 0; t < TabCount; t++)
		{
			std::vector<int> v;
			auto collect = [&](const std::string& group) {
				v.clear();
				Filter fits(group);
				auto add = [&](int i) { if (fits(all[i])) v.push_back(i); };
				if (t <= (int)Tab::Radio)
				{
					for (size_t i = 0; i < all.size(); i++) if ((int)all[i].kind == t) add((int)i);
				}
				else
					for (auto& id : t == (int)Tab::Favorites ? st.favorites : st.recent)
					{
						auto it = byId.find(id);
						if (it != byId.end()) add(it->second);
					}
			};
			collect(st.tabs[t].group);
			// 사라진 그룹으로 거르고 있었다면 전체로
			if (v.empty() && !st.tabs[t].group.empty()) { st.tabs[t].group.clear(); collect(""); }
			view[t] = std::move(v);
			int at = st.tabs[t].index;
			for (size_t i = 0; i < view[t].size(); i++) if (all[view[t][i]].id == st.tabs[t].id) at = (int)i;
			cur[t] = std::max(0, std::min(at, (int)view[t].size() - 1));
			float maxS = std::max(0, ((int)view[t].size() - lay::Rows) * lay::RowH);
			float s = std::min(scrollY[t], maxS);
			if (touching && t == (int)st.tab) { scrollY[t] = s; continue; }	// 손가락으로 미는 중에는 튀지 않게 둔다
			s = std::min(s, (float)cur[t] * lay::RowH);
			s = std::max(s, (float)(cur[t] - lay::Rows + 1) * lay::RowH);
			scrollY[t] = std::max(0.f, s);
		}
		remember();
	}

	void App::remember()
	{
		for (int t = 0; t < TabCount; t++)
		{
			if (view[t].empty()) continue;	// 채널이 돌아왔을 때를 위해 예전 위치를 남긴다
			st.tabs[t].index = cur[t];
			st.tabs[t].id = all[view[t][cur[t]]].id;
		}
	}

	const std::vector<Group>& App::groups() const
	{
		int t = (int)st.tab;
		std::vector<Group>& g = groupList;
		if (groupTab == t) return g;
		groupTab = t;
		g.assign(1, {"", tr(S::GroupAll), 0});
		std::unordered_map<std::string, size_t> at;
		std::map<std::string, int> lands;
		std::string other = tr(S::GroupOther);
		size_t own = 1;		// 사용자가 적은 그룹은 나온 순서대로, 받은 목록에만 있는 그룹은 이름순으로
		auto put = [&](const std::string& key, const std::string& name) {
			auto it = at.emplace(name, g.size());
			if (it.second) { g.push_back({key, name, 1}); return; }
			// 그룹이 없는 채널은 '기타'라는 이름의 그룹과 한 줄로 합친다
			Group& x = g[it.first->second];
			x.count++;
			if (key == NoGroup) x.key = key;
		};
		auto add = [&](const Channel& c) {
			g[0].count++;
			bool any = false;
			eachGroup(c.group, [&](const char* p, size_t n) { any = true; std::string s(p, n); put(s, s); });
			if (!any) put(NoGroup, other);
			if (!c.list) own = g.size();
			if (!c.land.empty()) lands[c.land]++;
		};
		if (t <= (int)Tab::Radio) { for (auto& c : all) if ((int)c.kind == t) add(c); }
		else for (auto& id : t == (int)Tab::Favorites ? st.favorites : st.recent) if (const Channel* c = find(id)) add(*c);
		std::sort(g.begin() + own, g.end(), [](const Group& a, const Group& b) { return (a.key == NoGroup) != (b.key == NoGroup) ? b.key == NoGroup : a.name < b.name; });
		// 한 나라의 채널뿐이면 '전체'와 같다
		if (lands.size() > 1 || (lands.size() == 1 && lands.begin()->second < g[0].count))
		{
			std::vector<std::string> order;
			for (auto& l : lands) order.push_back(l.first);
			std::sort(order.begin(), order.end(), countryBefore);
			for (auto& l : order) g.push_back({countryGroup(l), countryName(l), lands[l]});
		}
		return g;
	}

	bool App::chosen(const Group& g) const
	{
		if (group().empty() || g.key.empty()) return group().empty() && g.key.empty();
		return isCountryGroup(group()) || isCountryGroup(g.key) ? g.key == group() : g.name == groupName();
	}

	float App::maxScroll() const { return (float)std::max(0, ((int)rows().size() - lay::Rows) * lay::RowH); }

	void App::keepVisible()
	{
		float& s = scrollY[(int)st.tab];
		s = std::round(s / lay::RowH) * lay::RowH;
		int c = cursor();
		s = std::min(s, (float)c * lay::RowH);
		s = std::max(s, (float)(c - lay::Rows + 1) * lay::RowH);
		s = std::max(0.f, std::min(s, maxScroll()));
	}

	void App::settle()
	{
		float& s = scrollY[(int)st.tab];
		velocity = 0;
		s = std::max(0.f, std::min(maxScroll(), std::round(s / lay::RowH) * lay::RowH));
		int top = (int)(s / lay::RowH);
		cur[(int)st.tab] = std::max(top, std::min(cursor(), top + lay::Rows - 1));
		remember();
	}

	void App::setCursor(int i)
	{
		int n = (int)rows().size();
		if (!n) return;
		cur[(int)st.tab] = std::max(0, std::min(i, n - 1));
		velocity = 0;
		keepVisible();
		remember();
	}

	void App::moveCursor(int d)
	{
		int before = cursor();
		setCursor(before + d);
		if (cursor() != before) heard = Cue::Move;
	}

	void App::setTab(int t, int64_t now)
	{
		remember();
		velocity = 0;
		Tab before = st.tab;
		st.tab = (Tab)((t % TabCount + TabCount) % TabCount);
		if (st.tab != before) heard = Cue::Tab;
		keepVisible();
		dirty(now);
	}

	void App::toggleFavorite(const std::string& id, int64_t now)
	{
		auto& f = st.favorites;
		auto it = std::find(f.begin(), f.end(), id);
		bool add = it == f.end();
		if (add) f.push_back(id);
		else f.erase(it);
		remember();
		rebuild();
		const Channel* c = find(id);
		say(tr(add ? S::FavAdded : S::FavRemoved, (c ? *c : pb.channel()).label()), now, 1800);
		heard = add ? Cue::On : Cue::Off;
		dirty(now);
	}

	// ---- 재생

	std::vector<std::string> App::currentOrder() const
	{
		std::vector<std::string> o;
		for (int i : rows()) o.push_back(all[i].id);
		return o;
	}

	void App::startPlaying(const Channel& c, int64_t now)
	{
		Channel copy = c;
		pb.play(copy, currentOrder(), now);
		orderN = -1;
		orderAll = st.tab <= Tab::Radio && group().empty();
		dirty(now);
	}

	void App::playSelected(int64_t now)
	{
		if (rows().empty()) return;
		const Channel& c = all[rows()[cursor()]];
		// 이미 나오고 있는 방송이면 다시 연결하지 않고 재생 화면으로만 간다. 아직 안 나오는데 주소가 바뀌었으면 새 주소로 연결한다
		if (!(isCurrent(c) && pb.active() && (pb.state() == PlayState::Playing || pb.opened(c)))) startPlaying(c, now);
		scr = Screen::Player;
		heard = Cue::Ok;
		rev++;
	}

	bool App::canStep() const { return pb.hasChannel() && orderCount() > 1; }

	void App::countOrder() const
	{
		if (orderN >= 0) return;
		auto here = [this](const std::string& id) { return find(id) != nullptr; };
		orderN = pb.orderCount(here);
		orderAt = pb.orderIndex(here);
	}

	void App::step(int dir, int64_t now)
	{
		std::string id = pb.neighbor(dir, [this](const std::string& i) { return find(i) != nullptr; });
		if (id.empty()) { say(tr(pb.hasChannel() ? S::NoStep : S::NothingPlaying), now, 1600); heard = Cue::No; return; }
		pb.again(Channel(*find(id)), now);
		orderN = -1;
		heard = Cue::Ok;
		dirty(now);
	}

	void App::toggle(int64_t now)
	{
		if (!pb.hasChannel()) return;
		if (pb.active()) pb.stop();
		else
		{
			heard = Cue::Ok;
			const Channel* c = find(pb.channel().id);	// 목록이 바뀌었으면 새 주소로
			Channel next = c ? *c : pb.channel();
			std::vector<std::string> order;		// 그사이 늘어난 채널도 이전·다음으로 갈 수 있게 한다
			if (c && orderAll) for (auto& x : all) if (x.kind == c->kind) order.push_back(x.id);
			if (order.empty()) pb.again(next, now);
			else pb.play(next, order, now);
			orderN = -1;
		}
		rev++;
	}

	bool App::plays() const { return !canCast() || !st.cast || (pb.state() == PlayState::Playing && !outputs->casting()); }

	// A broadcast can't be paused, so pause stops it and play brings it back. The device isn't told what the app does and
	// may send "play" for both, or "pause" for both
	void App::media(MediaKey k, int64_t now)
	{
		if (!pb.hasChannel()) return;
		Cue before = heard;
		if (k == MediaKey::Next || k == MediaKey::Previous) step(k == MediaKey::Next ? 1 : -1, now);
		else if (k == MediaKey::Play || pb.active() || mediaStopped)
		{
			mediaStopped = pb.active();
			toggle(now);
		}
		heard = before;			// no menu sound for a button that isn't on this device
	}

	std::string App::outputName() const
	{
		return !plays() ? st.speaker.name : bt.audio.empty() ? tr(S::OutDevice) : bt.audioName;
	}

	std::vector<App::Out> App::outs() const
	{
		std::vector<Out> v{Out::Device};
		if (canCast()) v.push_back(Out::AirPlay);
		if (canBlue()) v.push_back(Out::Blue);
		return v;
	}

	int App::outRow(Out o) const
	{
		auto v = outs();
		for (size_t i = 0; i < v.size(); i++) if (v[i] == o) return (int)i;
		return 0;
	}

	void App::setOutput(const Receiver* r, int64_t now)
	{
		st.cast = r;
		if (r) st.speaker = *r;
		outputs->choose(r ? &st.speaker : nullptr, true);
		seekUntil = 0;
		say(r ? tr(S::OutThere, r->name) : tr(S::OutHere), now, r ? 4000 : 2600);
		if (onOutput) onOutput(r ? "airplay" : "this device");
		dirty(now);
	}

	void App::pollOutputs(int64_t now)
	{
		if (!canCast()) return;
		CastErr e = outputs->trouble();
		if (e != CastErr::None)
		{
			say(tr(e == CastErr::Code ? S::OutCodeLost : S::OutLost, st.speaker.name), now, 5000);
			if (onOutput) onOutput(e == CastErr::Code ? "speaker wants a code" : "speaker lost");
			if (st.cast) seekUntil = now + SeekSpeaker;
		}
		bool want = mod == Modal::Receivers || now < seekUntil;
		if (want != looking)
		{
			looking = want;
			lookSince = now;
			outputs->look(want);
		}
		bool late = looking && now - lookSince > LookPatience;
		if (late != lateLook) { lateLook = late; rev++; }
		std::vector<Receiver> v;
		if (!outputs->poll(v)) return;
		// The cursor and the finger stay on the same speaker when another one appears above it
		std::string at = modCur < (int)found.size() ? found[modCur].id : "";
		if (mod == Modal::Receivers) { if (v != found) pressTarget = 0; }
		found = std::move(v);
		if (mod == Modal::Receivers)
		{
			// Until the user moves, the cursor waits on the chosen speaker or at the top, whoever answers first
			int to = steered ? std::min(modCur, std::max(0, (int)found.size() - 1)) : 0;
			for (size_t i = 0; i < found.size(); i++) if (steered && found[i].id == at) to = (int)i;
			if (!steered && st.cast) for (size_t i = 0; i < found.size(); i++) if (found[i].id == st.speaker.id) to = (int)i;
			modCur = to;
			modTop = std::max(modCur - lay::ModalRows + 1, std::max(0, std::min({modTop, modCur, (int)found.size() - lay::ModalRows})));
		}
		for (auto& r : found) if (st.cast && r.id == st.speaker.id)
		{
			seekUntil = 0;
			if (r == st.speaker) continue;
			st.speaker = r;
			outputs->choose(&st.speaker, false);
			dirty(now);
		}
		rev++;
	}

	void App::useBlue(const BtDevice& d)
	{
		blue->use(d);
		bt.busy = d.mac;
		steered = true;
	}

	// The list again after the question, with the cursor on the same device
	void App::backToBlue(int64_t now)
	{
		openModal(Modal::Blue, now);
		for (size_t i = 0; i < bt.devices.size(); i++) if (bt.devices[i].mac == bluePick.mac) moveModal((int)i);
		steered = true;
	}

	void App::pollBlue(int64_t now)
	{
		if (!canBlue()) return;
		bool want = mod == Modal::Blue || mod == Modal::BlueSwap;
		if (want != blueLooks) { blueLooks = want; blue->look(want); }
		BtState s;
		if (blue->poll(s))
		{
			if (mod == Modal::Blue && !(s.devices == bt.devices))
			{
				// As in the list of AirPlay speakers: the user's cursor stays on the same device, or on the search below them
				pressTarget = 0;
				int to = steered && modCur >= (int)bt.devices.size() ? (int)s.devices.size() : steered ? std::min(modCur, (int)s.devices.size()) : 0;
				for (size_t i = 0; i < s.devices.size(); i++) if (steered && modCur < (int)bt.devices.size() && s.devices[i].mac == bt.devices[modCur].mac) to = (int)i;
				modCur = to;
				modTop = std::max(modCur - lay::ModalRows + 1, std::max(0, std::min({modTop, modCur, (int)s.devices.size() + 1 - lay::ModalRows})));
			}
			if (!bt.audio.empty() && s.audio.empty())
			{
				if (!blueLeft && s.busy.empty()) { say(tr(S::BlueLost, bt.audioName), now, 5000); if (onOutput) onOutput("bluetooth lost"); }
				blueLeft = false;
			}
			bt = s;
			rev++;
		}
		BtEvent e;
		while (blue->done(e))
		{
			if (onOutput) onOutput(e.err == BtErr::None ? "bluetooth" : e.err == BtErr::Off ? "bluetooth didn't turn on" : e.err == BtErr::Pair ? "bluetooth: can't pair" : e.err == BtErr::Stopped ? "bluetooth: canceled" : e.err == BtErr::Connect ? "bluetooth: can't connect" : "bluetooth: no sound device");
			if (e.err == BtErr::None)
			{
				// The radio comes back from the AirPlay speaker only now that the headphones are there
				if (canCast() && st.cast) { st.cast = false; seekUntil = 0; outputs->choose(nullptr, true); dirty(now); }
				blueLeft = false;
				if (mod == Modal::Blue) closeModal();
				say(tr(S::BlueThere, e.name), now, 3000);
				continue;
			}
			if (e.err == BtErr::Stopped) { say(tr(S::Cancelled), now, 2600); continue; }
			if (e.err == BtErr::Off && mod == Modal::Blue) leave(now);
			say(e.err == BtErr::Off ? std::string(tr(S::BlueCantOn)) : tr(e.err == BtErr::Pair ? S::BlueCantPair : e.err == BtErr::Connect ? S::BlueCantConnect : S::BlueNoSound, e.name), now, 6000);
		}
	}

	void App::setVolume(int v, int64_t now)
	{
		v = std::max(0, std::min(100, v));
		showVolume(false, v, now);
		if (v == volume()) return;
		if (onBlue())
		{
			bt.volume = v;
			blue->setVolume(v);
			return;
		}
		st.volume = v;
		player.setVolume(v);
		dirty(now);
	}

	void App::showVolume(bool device, int percent, int64_t now)
	{
		if (device && onBlue()) bt.volume = std::max(0, std::min(100, percent));	// the handheld's buttons change the same one
		card.device = device;
		card.percent = std::max(0, std::min(100, percent));
		cardUntil = now + 1500;
		rev++;
	}

	const char* App::primaryLabel() const
	{
		switch (pb.state())
		{
		case PlayState::Playing: return tr(S::Stop);
		case PlayState::Connecting: case PlayState::Waiting: return tr(S::Cancel);
		case PlayState::Failed: return tr(S::Retry);
		default: return tr(pb.hasChannel() && pb.channel().kind == Kind::Radio ? S::ListenAgain : S::WatchAgain);
		}
	}

	std::string App::status() const
	{
		std::string n = std::to_string(pb.retry()), max = std::to_string(Playback::MaxRetries);
		switch (pb.state())
		{
		case PlayState::Playing: return tr(pb.channel().kind == Kind::TV ? S::OnAirTv : S::OnAirRadio);
		case PlayState::Connecting: return pb.retry() ? tr(S::Reconnecting, n, max) : tr(S::Connecting);
		case PlayState::Waiting: return tr(S::WaitRetry, n, max);
		case PlayState::Failed: return tr(errText(pb.error()));
		case PlayState::Stopped: return tr(S::Stopped);
		default: return "";
		}
	}

	void App::suspend(int64_t now)
	{
		if (pb.active()) pb.stop();
		cancelImport(now);
		settle(now);
		if (mod == Modal::Phone) closeModal();	// 접속을 받는 화면은 깨어난 뒤에 다시 연다
		setSleep(0, now);
		wake(now);
		touching = dragging = false;
		pressTarget = 0;
		velocity = 0;
		lastTick = now;
		rev++;
	}

	void App::shutdown()
	{
		pb.stop();
		cancelImport(lastTick);
		remember();
		if (canWrite) storage.saveState(st);
		saveAt = 0;
	}

	void App::tick(int64_t now)
	{
		int64_t dt = std::max<int64_t>(0, std::min<int64_t>(100, now - lastTick));
		lastTick = now;
		PlayState before = pb.state();
		std::string title = pb.title();
		PlayerEvent e;
		while (player.poll(e)) pb.event(e, now);
		pb.tick(now);
		pollImport(now);
		pollUpdate(now);
		pollOutputs(now);
		pollBlue(now);
		if (pb.state() != before || pb.title() != title) rev++;
		if (!toastText.empty() && now >= toastUntil) { toastText.clear(); rev++; }
		if (card.percent >= 0 && now >= cardUntil) { card.percent = -1; rev++; }
		if (soonUntil && now >= soonUntil) { soonUntil = 0; rev++; }
		if (sleepAt)
		{
			int left = (int)((sleepAt - now + 59999) / 60000);
			if (left != sleepShown)
			{
				sleepShown = left;
				rev++;
				if (left == 1) { say(tr(S::SleepSoon), now, 6000); soonUntil = now + 6000; }
			}
			if (left <= 0)
			{
				setSleep(0, now);
				if (pb.active()) pb.stop();
				if (mod == Modal::Phone) closeModal();	// 아무도 보지 않는 동안 접속을 받지 않는다
				toastText.clear();
				off = PanelsOff::Both;
				slept = true;
				touching = dragging = false;
				pressTarget = 0;
				velocity = 0;
			}
		}
		if (velocity != 0 && !touching)
		{
			float& s = scrollY[(int)st.tab];
			s += velocity * dt;
			velocity *= std::pow(0.995f, (float)dt);
			if (s <= 0 || s >= maxScroll() || std::fabs(velocity) < 0.12f) settle();
			rev++;
		}
		if (saveAt && now >= saveAt)
		{
			saveAt = 0;
			remember();
			if (canWrite && !storage.saveState(st) && !saveFailed)
			{
				saveFailed = true;
				say(tr(S::SaveFailed), now, 4000);
			}
		}
	}

	// ---- 취침 타이머. 시간이 되면 방송을 멈추고 두 화면을 끈다. 앱을 끄거나 덮개를 닫으면 사라지고 저장하지 않는다

	namespace { constexpr int SleepMinutes[] = {0, 15, 30, 60, 90, 120}, SleepSteps = 6; }

	void App::setSleep(int step, int64_t now)
	{
		sleepStep = step;
		sleepShown = SleepMinutes[step];
		sleepAt = step ? now + SleepMinutes[step] * (int64_t)60000 : 0;
		soonUntil = 0;
		rev++;
	}

	void App::wake(int64_t now)
	{
		off = PanelsOff::None;
		if (slept) say(tr(S::SleepDone), now, 5000);
		slept = false;
		rev++;
	}

	// ---- 새 버전

	void App::lookForUpdate(bool asked)
	{
		lookAt = 0;
		updAsked = asked;
		upd = Upd::Looking;
		news = Release();
		updater->look();
		rev++;
	}

	void App::pressUpdate()
	{
		heard = Cue::Ok;
		switch (upd)
		{
		case Upd::Off: case Upd::Looking: heard = Cue::No; return;
		case Upd::Ready: quit = again = true; return;
		case Upd::Loading:
			updater->cancel();
			upd = Upd::Found;
			heard = Cue::Off;
			if (onUpdate) onUpdate("download stopped");
			break;
		default:
			if (upd == Upd::Found || !news.version.empty())
			{
				upd = Upd::Loading;
				updShown = 0;
				updater->fetch(news);
			}
			else lookForUpdate(true);
		}
		rev++;
	}

	void App::pollUpdate(int64_t now)
	{
		if (!updater) return;
		if (lookAt && now >= lookAt) lookForUpdate(false);
		if (upd == Upd::Loading && updShown != updater->percent())
		{
			updShown = updater->percent();
			if (mod == Modal::About) rev++;
		}
		IUpdater::Result r;
		if (updater->poll(r))
		{
			updWhy = r.why;
			updNet = r.net;
			bool ok = r.why == UpErr::None;
			std::string said;
			if (upd == Upd::Looking)
			{
				bool newer = ok && compareVersions(r.release.version, updater->installed()) > 0;
				if (newer) news = r.release;
				// 켤 때 저절로 본 것은 실패해도 알리지 않는다
				upd = newer ? Upd::Found : ok ? Upd::Latest : updAsked ? Upd::Failed : Upd::Idle;
				if (newer && !updAsked) updSay = S::UpdNews;
				if (ok) said = r.release.version + (newer ? " is out" : " is the newest");
			}
			else if (upd == Upd::Loading)
			{
				upd = ok ? Upd::Ready : Upd::Failed;
				updSay = ok ? S::UpdReadySay : S::UpdFailedSay;
				if (ok) said = news.version + " is ready for the next start";
				// 릴리스의 파일이 바뀌었을 수 있다. 다시 시도하면 새로 확인한다
				if (r.why == UpErr::Damaged || r.why == UpErr::Unpack) news = Release();
			}
			if (!ok) said = std::string(upErrKey(r.why)) + (r.why == UpErr::Net ? std::string(" ") + errKey(r.net) : "");
			if (onUpdate) onUpdate(said);
			rev++;
		}
		if (updSay == S::None) return;
		if (mod == Modal::About) updSay = S::None;		// 창에서 이미 보고 있다
		else if (mod == Modal::None && scr == Screen::List && off == PanelsOff::None && toastText.empty())
		{
			say(tr(updSay, news.version), now, 6000);
			updSay = S::None;
		}
	}

	std::string App::updateNote() const
	{
		switch (upd)
		{
		case Upd::Off: return tr(S::UpdOff);
		case Upd::Latest: return tr(S::UpdLatest);
		case Upd::Found: return tr(S::UpdFoundNote, std::to_string((news.size + 500000) / 1000000));
		case Upd::Loading: return tr(S::UpdLoadingNote);
		case Upd::Ready: return tr(S::UpdReadyNote);
		case Upd::Failed:
			switch (updWhy)
			{
			case UpErr::Nothing: return tr(S::UpdNothing);
			case UpErr::Space: return tr(S::UpdSpace);
			case UpErr::Net: return tr(updNet == Err::Tls ? S::ErrTls : updNet == Err::Denied ? S::UpdBusy : S::UpdNet);
			default: return tr(S::UpdDamaged);
			}
		default: return "";
		}
	}

	// ---- 창

	std::vector<std::string> App::modalItems() const
	{
		std::vector<std::string> v;
		switch (mod)
		{
		case Modal::Menu:
			v = {tr(S::TitleSearch), tr(S::TitleDetail), tr(S::TitlePhone), tr(S::Reload), tr(S::TitleSettings), tr(S::ScreenOff), tr(S::Exit)};
			break;
		case Modal::Groups:
			for (auto& g : groups()) v.push_back(g.name);
			break;
		case Modal::Settings:
			v = {std::string(tr(S::TitleGeneral)) + "\t" + langName(st.lang),
				std::string(tr(S::TitleDisplay)) + "\t" + tr(themeName(st.theme)),
				std::string(tr(S::TitleSound)) + (sleepLeft() ? "\t" + tr(S::Minutes, sleepLeft()) : ""),
				tr(S::TitleAbout) + (news.version.empty() ? "" : "\t" + news.version)};
			break;
		case Modal::General:
			v = {std::string(tr(S::SetLanguage)) + "\t" + langName(st.lang),
				std::string(tr(S::SetStartTab)) + "\t" + tr(st.startTab < 0 ? S::LastTab : tabName(st.startTab))};
			break;
		case Modal::Display:
			v = {std::string(tr(S::SetTheme)) + "\t" + tr(themeName(st.theme)),
				std::string(tr(S::SetSystemAccent)) + "\t" + tr(st.systemAccent ? S::On : S::Off),
				std::string(tr(S::SetWaves)) + "\t" + tr(!st.waves ? S::RadioStill : st.visuals && onNextVisual ? S::RadioVisuals : S::RadioPicture)};
			break;
		case Modal::Sound:
			v = {std::string(tr(S::SetSounds)) + "\t" + (st.menuSounds ? std::to_string(st.menuSounds) + "%" : tr(S::Off)),
				std::string(tr(S::SetSleep)) + "\t" + (sleepStep ? tr(S::Minutes, SleepMinutes[sleepStep]) : tr(S::Off))};
			if (hasOutput()) v.push_back(tr(S::MenuOutput) + std::string("\t") + outputName());
			break;
		case Modal::About:
			switch (upd)
			{
			case Upd::Looking: v.push_back(tr(S::UpdLooking)); break;
			case Upd::Found: v.push_back(tr(S::UpdGet, news.version)); break;
			case Upd::Loading: v.push_back(tr(S::UpdStop) + std::string("\t") + std::to_string(updShown) + "%"); break;
			case Upd::Ready: v.push_back(tr(S::UpdRestart)); break;
			case Upd::Failed: v.push_back(tr(S::Retry)); break;
			default: v.push_back(tr(S::UpdLook));
			}
			v.push_back(std::string(tr(S::SetUpdates)) + "\t" + tr(st.updates ? S::On : S::Off));
			v.push_back(tr(S::TitleCredits));
			break;
		case Modal::Add:
			v = {tr(S::AddPhone), tr(S::AddTv), tr(S::AddFree), tr(S::AddRadio)};
			for (size_t i = 0; i < links.size(); i++)
				v.push_back(links[i].label() + "\t" + (coming.on && coming.list.id == links[i].id ? progress() : tr(S::ChannelCount, (int)linked[i].channels.size())));
			if (coming.on && !coming.list.id) v.push_back(coming.list.label() + "\t" + progress());
			break;
		case Modal::Countries:
			if (landLead()) v = {tr(S::AllCountries)};
			for (auto& c : codes) v.push_back(countryName(c));
			break;
		case Modal::List:
			if (coming.on && coming.list.id == pickedList) v.push_back(tr(S::ListStop));
			else v.push_back(tr(S::Refresh));
			if (pickedList) v.push_back(tr(S::ListDelete));
			break;
		case Modal::Output:
			for (Out o : outs())
				v.push_back(o == Out::Device ? tr(S::OutDeviceRow) : o == Out::AirPlay ? tr(S::OutAirPlay) + (st.cast ? "\t" + st.speaker.name : "")
					: tr(S::OutBlue) + std::string("\t") + (!bt.audio.empty() ? bt.audioName : bt.on || bt.starting ? "" : tr(S::Off)));
			break;
		case Modal::Receivers:
			for (auto& r : found) v.push_back(r.name + (r.asksCode() ? "\t" + std::string(tr(S::OutCode)) : ""));
			break;
		case Modal::Blue:
			for (auto& d : bt.devices) v.push_back(d.name + "\t" + tr(d.mac == bt.busy ? bt.stopping ? S::BlueStopping : S::BlueBusy : d.connected ? S::BlueConnected : d.paired ? S::BluePaired : S::BlueNew));
			v.push_back(tr(bt.starting ? S::BlueStarting : bt.searching ? S::BlueSearching : S::BlueSearch));
			break;
		case Modal::Report:
			// 휴대폰 파일은 이름이 길어 행 번호가 잘리므로 .m3u를 뺀다
			for (auto& i : problems) v.push_back((startsWith(i.file, "phone-") ? i.file.substr(0, i.file.find('.')) : i.file) + (i.line ? " " + tr(S::LineNo, i.line) : "") + "\t" + tr(i.reason));
			break;
		default: break;
		}
		return v;
	}

	void App::openModal(Modal m, int64_t now)
	{
		if (m == Modal::Detail)
		{
			// 재생 화면에서는 나오는 방송, 목록에서는 선택한 채널
			const Channel* c = nullptr;
			if (scr == Screen::Player && pb.hasChannel()) c = &pb.channel();
			else if (!rows().empty()) c = &all[rows()[cursor()]];
			if (!c) { say(tr(S::NoSelection), now, 1600); closeModal(); heard = Cue::No; return; }
			detailCh = *c;
			detailSet = true;
		}
		if (m == Modal::Phone)
		{
			if (!canWrite) { say(tr(S::PhoneCantSave), now, 4000); closeModal(); heard = Cue::No; return; }
			phoneUrl.clear();
		}
		if (m == Modal::Countries) codes = place == Shelf::FreeTv ? freeTvCountries() : listedCountries(shelfKind());
		if (m == Modal::Search)
		{
			if (all.empty()) { say(tr(S::EmptyTitle), now, 1600); closeModal(); heard = Cue::No; return; }
			look.open(all);
			keysOn = true;
			keyCur = Search::Cols;		// 숫자 아래의 첫 글자
		}
		mod = m;
		heard = Cue::Ok;
		modCur = modTop = 0;
		if (m == Modal::Groups)
		{
			auto& g = groups();
			for (size_t i = 1; i < g.size(); i++) if (chosen(g[i])) modCur = (int)i;
			modTop = std::max(0, modCur - lay::ModalRows + 1);
		}
		if (m == Modal::Countries) modCur = lang() == Lang::En ? 0 : landLead();		// 그 언어를 쓰는 나라가 맨 앞이다
		if (m == Modal::Output) modCur = outRow(outNow());
		if (m == Modal::Blue) steered = false;
		if (m == Modal::Receivers) { found.clear(); lateLook = steered = false; }
		touching = dragging = false;
		pressTarget = 0;
		velocity = 0;
		rev++;
	}

	void App::closeModal()
	{
		if (!phoneNew.empty())
		{
			// 방금 넣은 채널을 바로 고를 수 있게 목록의 그 자리로. 다시 지운 것은 건너뛴다
			while (!phoneNew.empty() && !find(phoneNew.back())) phoneNew.pop_back();
			if (!phoneNew.empty()) { scr = Screen::List; focus(phoneNew.back()); }
			phoneNew.clear();
		}
		phoneUrl.clear();
		if (mod == Modal::Search) look.close();
		mod = Modal::None;
		heard = Cue::Back;
		detailSet = false;
		rev++;
	}

	// 채널 추가와 설정에서 연 창은 그 창으로 돌아가고, 나머지는 닫는다
	void App::leave(int64_t now)
	{
		if (mod == Modal::Credits)
		{
			openModal(Modal::About, now);
			moveModal(CreditsItem);
			heard = Cue::Back;
			return;
		}
		for (int row = 0; row < (int)std::size(SettingsPages); row++)
		{
			if (mod != SettingsPages[row]) continue;
			openModal(Modal::Settings, now);
			moveModal(row);
			heard = Cue::Back;
			return;
		}
		if (mod == Modal::Output && outputFromSettings)
		{
			openModal(Modal::Sound, now);
			moveModal(OutputRow);
			heard = Cue::Back;
			return;
		}
		if (mod == Modal::BlueSwap) { backToBlue(now); heard = Cue::Back; return; }
		if (mod == Modal::Receivers || mod == Modal::Blue || mod == Modal::BlueOn)
		{
			int row = outRow(mod == Modal::Receivers ? Out::AirPlay : Out::Blue);
			openModal(Modal::Output, now);
			moveModal(row);
			heard = Cue::Back;
			return;
		}
		if (mod != Modal::Countries && mod != Modal::List && mod != Modal::DropList) { closeModal(); return; }
		int row = landRow();
		if (mod != Modal::Countries)
		{
			row = AddRows;
			while (row - AddRows < (int)links.size() && links[row - AddRows].id != pickedList) row++;
		}
		openModal(Modal::Add, now);
		moveModal(std::min(row, lastRow()));
		heard = Cue::Back;
	}

	void App::moveModal(int to)
	{
		if (modCur != to) { heard = Cue::Move; steered = true; }
		modCur = to;
		modTop = std::max(modCur - modalRows() + 1, std::min(modTop, modCur));
		rev++;
	}

	int App::section(int i) const
	{
		if (mod == Modal::Countries) return i < landLead() ? 0 : (int)countryInitial(codes[i - landLead()]);
		const std::string& key = groups()[i].key;
		return isCountryGroup(key) ? (int)countryInitial(key.substr(1)) : 0;
	}

	void App::jump(int dir)
	{
		int n = modalCount(), to = std::min(modCur, n - 1), here = section(to);
		if (dir > 0)
		{
			while (to < n && section(to) == here) to++;
			if (to == n) return;
		}
		else
		{
			if (to && section(to - 1) != here) here = section(--to);
			while (to && section(to - 1) == here) to--;
		}
		moveModal(to);
		modTop = std::max(0, std::min(to, n - lay::ModalRows));
	}

	// wrap: A나 터치는 한 방향뿐이라 끝에서 처음으로 돌아간다. 음량은 ← →로는 양 끝에서 멈춘다
	void App::changeSetting(int i, int dir, bool wrap, int64_t now)
	{
		if (mod == Modal::General && i == 0)
		{
			remember();
			st.lang = (Lang)(((int)st.lang + dir + LangCount) % LangCount);
			setLang(st.lang);
			toastText.clear();
			rebuild();	// 그룹이 없는 채널을 묶는 이름이 바뀐다
		}
		else if (mod == Modal::General && i == 1) st.startTab = (st.startTab + 1 + dir + TabCount + 1) % (TabCount + 1) - 1;
		else if (mod == Modal::Display && i == ThemeRow) st.theme = (ThemeId)(((int)st.theme + dir + ThemeCount) % ThemeCount);
		else if (mod == Modal::Display && i == AccentRow) st.systemAccent = !st.systemAccent;
		else if (mod == Modal::Display && i == WavesRow)
		{
			// Visuals, picture, still picture. Without visuals only the last two
			int first = onNextVisual ? 0 : 1, n = 3 - first, at = !st.waves ? 2 : st.visuals && onNextVisual ? 0 : 1;
			at = first + (at - first + dir + n) % n;
			st.waves = at != 2;
			if (onNextVisual) st.visuals = at == 0;
		}
		else if (mod == Modal::Sound && i == SoundsRow)
		{
			int step = st.menuSounds / SoundStep + dir, last = 100 / SoundStep;
			int v = SoundStep * (wrap && step > last ? 0 : std::max(0, std::min(step, last)));
			if (v == st.menuSounds) return;
			st.menuSounds = v;
		}
		else if (mod == Modal::Sound && i == SleepRow)
		{
			int step = sleepStep + dir;
			step = wrap && step >= SleepSteps ? 0 : std::max(0, std::min(step, SleepSteps - 1));
			if (step == sleepStep) return;
			setSleep(step, now);
		}
		else return;
		heard = Cue::Ok;
		dirty(now);
	}

	void App::toggleVisualFull(int64_t now)
	{
		st.visualFull = !st.visualFull;
		heard = Cue::Ok;
		rev++;
		dirty(now);
	}

	void App::toggleFill(int64_t now)
	{
		st.fill = !st.fill;
		say(tr(st.fill ? S::FillOn : S::FillOff), now, 2500);
		heard = Cue::Ok;
		dirty(now);
	}

	void App::screenOff(int64_t now)
	{
		(void)now;
		// 라디오는 두 화면을, TV는 조작 화면만 끈다. 아무 버튼이나 누르면 돌아온다
		off = pb.active() && pb.channel().kind == Kind::TV ? PanelsOff::Bottom : PanelsOff::Both;
		heard = Cue::Back;
		rev++;
	}

	void App::modalPick(int i, int64_t now)
	{
		switch (mod)
		{
		case Modal::Menu:
			closeModal();
			if (i == 0) openModal(Modal::Search, now);
			else if (i == 1) openModal(Modal::Detail, now);
			else if (i == 2) openModal(Modal::Add, now);
			else if (i == 3)
			{
				reload(now);
				Cue result = heard;		// 결과 창이 열려도 읽은 결과의 소리를 낸다
				if (!problems.empty()) openModal(Modal::Report, now);
				heard = result;
			}
			else if (i == 4) openModal(Modal::Settings, now);
			else if (i == 5) screenOff(now);
			else openModal(Modal::Exit, now);
			break;
		case Modal::Groups:
		{
			if (i < 0 || i >= (int)groups().size()) return;
			remember();
			st.tabs[(int)st.tab].group = std::string(groups()[i].key);
			st.tabs[(int)st.tab].index = 0;		// 보던 채널이 그 그룹에 없으면 첫 줄로
			rebuild();
			scr = Screen::List;		// 재생 화면에서 골랐다면 거른 목록을 보여 준다
			closeModal();
			heard = Cue::Ok;
			dirty(now);
			break;
		}
		case Modal::Settings:
			if (i >= 0 && i < (int)std::size(SettingsPages)) openModal(SettingsPages[i], now);
			break;
		case Modal::General:
		case Modal::Display:
		case Modal::Sound:
			if (mod == Modal::Sound && i == OutputRow && hasOutput())
			{
				outputFromSettings = true;
				openModal(Modal::Output, now);
			}
			else changeSetting(i, 1, true, now);
			break;
		case Modal::About:
			if (i == UpdateItem) pressUpdate();
			else if (i == AutoItem) { st.updates = !st.updates; heard = Cue::Ok; dirty(now); }
			else openModal(Modal::Credits, now);
			break;
		case Modal::Search:
		{
			// 고른 채널이 있는 탭과 행으로 옮겨 재생한다. 이전·다음은 그 목록의 순서를 따른다
			std::string id = all[look.found()[i]].id;
			closeModal();
			focus(id);
			playSelected(now);
			break;
		}
		case Modal::Add:
			if (i == 0) openModal(Modal::Phone, now);
			else if (i < AddRows)
			{
				place = (Shelf)(i - 1);
				openModal(Modal::Countries, now);
			}
			else
			{
				pickedList = i - AddRows < (int)links.size() ? links[i - AddRows].id : 0;
				openModal(Modal::List, now);
			}
			break;
		case Modal::Countries:
		{
			std::string code = i < landLead() ? "" : codes[i - landLead()];
			std::string url = place == Shelf::IptvOrg ? iptvOrgList(code) : place == Shelf::FreeTv ? freeTvList(code) : radioBrowserList(code);
			if (!importList(shelfKind(), url, "", now)) break;
			leave(now);
			heard = Cue::Ok;
			break;
		}
		case Modal::List:
			if (i == 1) { openModal(Modal::DropList, now); break; }
			if (coming.on && coming.list.id == pickedList) cancelImport(now);
			else if (const LinkedList* l = picked()) { LinkedList again = *l; if (!importList(again.kind, again.url, "", now)) break; }
			leave(now);
			heard = Cue::Ok;
			break;
		case Modal::DropList:
		{
			bool gone = i == 1 && dropList(pickedList, now);
			leave(now);
			if (i == 1) heard = gone ? Cue::Off : Cue::No;
			break;
		}
		case Modal::Output:
		{
			auto v = outs();
			if (i < 0 || i >= (int)v.size()) return;
			if (v[i] == Out::AirPlay) { openModal(Modal::Receivers, now); break; }
			if (v[i] == Out::Blue) { openModal(bt.on || bt.starting ? Modal::Blue : Modal::BlueOn, now); break; }
			closeModal();
			if (canCast() && st.cast) setOutput(nullptr, now);
			if (!bt.audio.empty())
			{
				blueLeft = true;
				blue->leave();
				say(tr(S::OutHere), now, 2600);
				if (onOutput) onOutput("this device, bluetooth disconnected");
			}
			heard = Cue::Ok;
			break;
		}
		case Modal::BlueOn:
			if (i != 1) { leave(now); break; }
			blue->turnOn();
			bt.starting = true;
			openModal(Modal::Blue, now);
			break;
		case Modal::BlueSwap:
			if (i != 1) { leave(now); break; }
			backToBlue(now);
			useBlue(bluePick);
			heard = Cue::Ok;
			break;
		case Modal::Blue:
		{
			if (i >= 0 && i < (int)bt.devices.size() && bt.devices[i].mac == bt.busy && !bt.stopping)
			{
				blue->stop();
				bt.stopping = true;
				heard = Cue::Off;
				rev++;
				break;
			}
			if (i < 0 || i > (int)bt.devices.size() || !bt.busy.empty() || bt.starting) { heard = Cue::No; return; }
			if (i == (int)bt.devices.size())
			{
				if (bt.searching) { heard = Cue::No; return; }
				blue->search();
				bt.searching = steered = true;
			}
			else if (!bt.audio.empty() && bt.devices[i].mac != bt.audio)
			{
				bluePick = bt.devices[i];
				openModal(Modal::BlueSwap, now);
				break;
			}
			else useBlue(bt.devices[i]);
			heard = Cue::Ok;
			rev++;
			break;
		}
		case Modal::Receivers:
		{
			if (i < 0 || i >= (int)found.size()) return;
			Receiver r = found[i];
			closeModal();
			setOutput(&r, now);
			heard = Cue::Ok;
			break;
		}
		case Modal::Exit:
			if (i == 1) quit = true;
			closeModal();
			break;
		case Modal::Delete:
		{
			bool gone = i == 1 && deleteAdded(detailCh.id, now);
			closeModal();
			if (i == 1) heard = gone ? Cue::Off : Cue::No;
			break;
		}
		default: closeModal(); break;
		}
	}

	void App::modalButton(Btn b, int64_t now)
	{
		if (b == Btn::B || (b == Btn::Start && mod == Modal::Menu)) { leave(now); return; }
		if (asking())
		{
			if (b == Btn::A) modalPick(modCur, now);
			else if (b == Btn::Left || b == Btn::Right)
			{
				int to = b == Btn::Right;
				if (modCur != to) heard = Cue::Move;
				modCur = to;
			}
			rev++;
			return;
		}
		if (mod == Modal::Detail)
		{
			if (b == Btn::A) closeModal();
			else if (b == Btn::X && isAdded(detailCh)) openModal(Modal::Delete, now);
			return;
		}
		if (mod == Modal::Credits) { if (b == Btn::A) leave(now); return; }
		if (mod == Modal::Phone) return;
		if (mod == Modal::Search) { searchButton(b, now); return; }
		int n = (int)modalItems().size();
		int d = b == Btn::Up ? -1 : b == Btn::Down ? 1 : 0;
		if (mod == Modal::Settings && (b == Btn::Left || b == Btn::Right)) return;
		if (editingSettings() && (b == Btn::Left || b == Btn::Right)) { changeSetting(modCur, b == Btn::Left ? -1 : 1, false, now); return; }
		if (mod == Modal::About && (b == Btn::Left || b == Btn::Right)) { if (modCur == AutoItem) modalPick(modCur, now); return; }
		if ((mod == Modal::Groups || mod == Modal::Countries) && (b == Btn::L || b == Btn::R)) { jump(b == Btn::L ? -1 : 1); return; }
		if (b == Btn::Left) d = -lay::ModalRows;
		if (b == Btn::Right) d = lay::ModalRows;
		if (mod == Modal::Report)
		{
			if (b == Btn::A) { closeModal(); return; }
			int before = modTop;
			modTop = std::max(0, std::min(modTop + d, n - lay::ModalRows));
			if (modTop != before) heard = Cue::Move;
			rev++;
			return;
		}
		if (d) moveModal(std::max(0, std::min(modCur + d, n - 1)));
		else if (b == Btn::A) modalPick(modCur, now);
	}

	// ---- 채널 검색

	void App::typeLetter(int i)
	{
		if (!look.type(look.keys()[i])) { heard = Cue::No; return; }
		modCur = modTop = 0;
		heard = look.found().empty() ? Cue::No : Cue::Ok;
		rev++;
	}

	void App::eraseLetter()
	{
		if (!look.erase()) { heard = Cue::No; return; }
		modCur = modTop = 0;
		if (look.found().empty()) keysOn = true;
		heard = Cue::Back;
		rev++;
	}

	// 자판의 맨 윗줄에서 ↑, 또는 START로 결과에 간다. 결과의 끝에서 ↓, 또는 START로 자판에 돌아온다
	void App::searchButton(Btn b, int64_t now)
	{
		int keys = (int)look.keys().size(), n = modalCount(), rows = modalRows();
		if (b == Btn::X) { eraseLetter(); return; }
		if (b == Btn::A) { if (keysOn) typeLetter(keyCur); else modalPick(modCur, now); return; }
		bool was = keysOn;
		int key = keyCur, cur = modCur;
		if (b == Btn::Start) { if (!keysOn || n) keysOn = !keysOn; else heard = Cue::No; }
		else if (keysOn)
		{
			int col = key % Search::Cols, start = key - col, width = std::min(Search::Cols, keys - start);
			if (b == Btn::Left) keyCur = start + (col + width - 1) % width;
			else if (b == Btn::Right) keyCur = start + (col + 1) % width;
			else if (b == Btn::Down && start + Search::Cols < keys) keyCur = std::min(key + Search::Cols, keys - 1);
			else if (b == Btn::Up && start) keyCur = key - Search::Cols;
			else if (b == Btn::Up && n) keysOn = false;
		}
		else
		{
			int d = b == Btn::Up ? -1 : b == Btn::Down ? 1 : b == Btn::Left ? -rows : b == Btn::Right ? rows : 0;
			if (b == Btn::Down && cur == n - 1) keysOn = true;
			modCur = std::max(0, std::min(cur + d, n - 1));
			modTop = std::max(modCur - rows + 1, std::min(modTop, modCur));
		}
		if (keysOn != was || keyCur != key || modCur != cur) { heard = Cue::Move; rev++; }
	}

	// ---- 버튼

	void App::back(int64_t now)
	{
		// 연결 중이면 먼저 취소한다. 다음 B가 목록 복귀나 종료 확인이다
		if (pb.state() == PlayState::Connecting || pb.state() == PlayState::Waiting)
		{
			pb.stop();
			say(tr(S::Cancelled), now, 1600);
			return;
		}
		if (scr == Screen::Player) { scr = Screen::List; heard = Cue::Back; rev++; }
		else openModal(Modal::Exit, now);
	}

	void App::button(Btn b, int64_t now, bool again)
	{
		if (again && (b == Btn::Up || b == Btn::Down) && scr == Screen::Player && mod == Modal::None) return;	// 그림 크기가 깜빡이지 않게
		bool onAir = pb.active();
		heard = Cue::None;
		press(b, now);
		ring(onAir);
	}

	// onAir는 누르기 전의 상태다. 듣던 방송을 멈추거나 채널을 넘기는 버튼도 조용하고, 방송을 처음 켜는 버튼은 소리가 난다
	void App::ring(bool onAir)
	{
		if (!onAir && heard != Cue::None && st.menuSounds && !quit && onCue) onCue(heard, st.menuSounds);
		heard = Cue::None;
	}

	void App::press(Btn b, int64_t now)
	{
		if (b == Btn::None) return;
		if (off != PanelsOff::None) { wake(now); return; }
		if (velocity != 0) settle();		// 보이지 않는 행에 대고 누른 것이 되지 않게
		if (mod != Modal::None) { modalButton(b, now); return; }
		if (b == Btn::Start) { openModal(Modal::Menu, now); return; }
		if (all.empty() && scr == Screen::List)
		{
			if (b == Btn::A) openModal(Modal::Add, now);
			else if (b == Btn::X) reload(now);
			else if (b == Btn::B) back(now);
			else if (b == Btn::Select && pb.hasChannel()) { scr = Screen::Player; heard = Cue::Ok; rev++; }
			return;
		}
		if (b == Btn::B) { back(now); return; }
		if (b == Btn::Y) { openModal(Modal::Groups, now); return; }
		if (scr == Screen::Player)
		{
			int before = volume();
			switch (b)
			{
			case Btn::A: toggle(now); break;
			case Btn::L: step(-1, now); break;
			case Btn::R: step(1, now); break;
			case Btn::Up:
				if (canFill()) toggleFill(now);
				else if (canSkipVisual()) { onNextVisual(); rev++; }
				break;
			case Btn::Down: if (canSkipVisual()) toggleVisualFull(now); break;
			case Btn::Left: setVolume(volume() - 5, now); break;
			case Btn::Right: setVolume(volume() + 5, now); break;
			case Btn::X: if (pb.hasChannel()) toggleFavorite(pb.channel().id, now); break;
			case Btn::Select: scr = Screen::List; heard = Cue::Back; rev++; break;
			default: break;
			}
			if (volume() != before) heard = Cue::Move;
			return;
		}
		switch (b)
		{
		case Btn::Up: moveCursor(-1); dirty(now); break;
		case Btn::Down: moveCursor(1); dirty(now); break;
		case Btn::Left: moveCursor(-lay::Rows); dirty(now); break;
		case Btn::Right: moveCursor(lay::Rows); dirty(now); break;
		case Btn::L: setTab((int)st.tab - 1, now); break;
		case Btn::R: setTab((int)st.tab + 1, now); break;
		case Btn::A: playSelected(now); break;
		case Btn::X: if (!rows().empty()) toggleFavorite(all[rows()[cursor()]].id, now); break;
		case Btn::Select:
			if (pb.hasChannel()) { scr = Screen::Player; heard = Cue::Ok; rev++; }
			else { say(tr(S::NothingPlaying), now, 1600); heard = Cue::No; }
			break;
		default: break;
		}
	}

	// ---- 터치

	int App::hit(int x, int y) const
	{
		using namespace lay;
		if (mod != Modal::None)
		{
			if (asking())
			{
				for (int i = 0; i < 2; i++) if (confirm(i).has(x, y)) return HConfirm + i;
				return HNone;
			}
			if (modalClose().has(x, y)) return HModalClose;
			if (mod == Modal::Detail) return isAdded(detailCh) && deleteRow.has(x, y) ? HDelete : HNone;
			if (mod == Modal::Phone || mod == Modal::Credits) return HNone;
			int n = modalCount(), rows = modalRows();
			bool finding = mod == Modal::Search;
			for (int i = 0; i < rows && modTop + i < n; i++) if ((finding ? findRow(i) : modalRow(i)).has(x, y)) return HModal + modTop + i;
			if (!finding) return HNone;
			if (findErase.has(x, y)) return HErase;
			for (int i = 0; i < (int)look.keys().size(); i++) if (findKey(rows, i).has(x, y)) return HLetter + i;
			return HNone;
		}
		if (scr == Screen::Player)
		{
			if (showsOutput() && outputTouch.has(x, y)) return HOutput;
			if (volumeTouch.has(x, y)) return HVolume;
			for (int i = 0; i < 10; i++) if (key(i).has(x, y)) return HKey + i;
			for (int i = 0; i < 3; i++) if (foot(i).has(x, y)) return HFoot + i;
			if (canFill() && lay::fill.has(x, y)) return HFill;
			if (canSkipVisual()) for (int i = 0; i < 2; i++) if (visual(i).has(x, y)) return HVisual + i;
			return HNone;
		}
		if (all.empty())
		{
			for (int i = 0; i < 4; i++) if (empty(i).has(x, y)) return HEmpty + i;
			return HNone;
		}
		for (int i = 0; i < TabCount; i++) if (lay::tab(i).has(x, y)) return HTab + i;
		for (int i = 0; i < 2; i++) if (tabKey(i).has(x, y)) return HTab + 10 + i;
		if (nowBar.has(x, y)) return HNow;
		if (groupBox.has(x, y)) return HGroup;
		if (list.has(x, y))
		{
			int row = (int)((y - ListY + scroll()) / RowH);
			if (row >= 0 && row < (int)rows().size()) return (x >= StarX ? HStar : HRow) + row;
			return HNone;
		}
		for (int i = 0; i < 4; i++) if (control(i).has(x, y)) return HControl + i;
		return HNone;
	}

	void App::touch(Touch t, int x, int y, int64_t now)
	{
		bool onAir = pb.active();
		heard = Cue::None;
		finger(t, x, y, now);
		ring(onAir);
	}

	void App::finger(Touch t, int x, int y, int64_t now)
	{
		if (t == Touch::Down)
		{
			if (off != PanelsOff::None) { wake(now); swallow = true; return; }
			touching = true;
			dragging = false;
			// 미끄러지는 목록을 짚으면 멈추기만 한다
			bool gliding = velocity != 0;
			velocity = 0;
			downX = x; downY = lastY = y;
			lastMove = now;
			pressTarget = gliding ? (int)HNone : hit(x, y);
			dragFrom = scroll();
			if (pressTarget == HVolume) setVolume((x - lay::volume.x) * 100 / lay::volume.w, now);
			rev++;
			return;
		}
		if (swallow) { if (t == Touch::Up) swallow = false; return; }
		if (!touching) return;
		if (t == Touch::Move)
		{
			if (pressTarget == HVolume) { setVolume((x - lay::volume.x) * 100 / lay::volume.w, now); return; }
			bool listDrag = mod == Modal::None && scr == Screen::List && lay::list.has(downX, downY);
			// 밀어서 넘길 것이 있는 창에서만 끌기로 본다. 아니면 손가락이 조금만 미끄러져도 버튼이 말없이 취소된다
			int rows = modalRows();
			bool inRows = mod == Modal::Search ? downY >= lay::FindY && downY < lay::FindY + rows * lay::ModalRowH : downY >= lay::ModalY;
			bool modalDrag = mod != Modal::None && inRows && modalCount() > rows;
			if (!dragging && std::abs(y - downY) > 12 && (listDrag || modalDrag))
			{
				dragging = true;
				if (modalDrag) dragFrom = (float)modTop;
				pressTarget = 0;
			}
			else if (!dragging && pressTarget && hit(x, y) != pressTarget) { pressTarget = 0; rev++; }
			if (dragging && listDrag)
			{
				scrollY[(int)st.tab] = std::max(0.f, std::min(maxScroll(), dragFrom - (y - downY)));
				if (now > lastMove) velocity = 0.6f * velocity + 0.4f * (lastY - y) / (float)(now - lastMove);
				rev++;
			}
			else if (dragging && modalDrag)
			{
				steered = true;
				modTop = std::max(0, std::min((int)dragFrom - (y - downY) / lay::ModalRowH, modalCount() - rows));
				modCur = std::max(modTop, std::min(modCur, modTop + rows - 1));
				rev++;
			}
			lastY = y;
			lastMove = now;
			return;
		}
		touching = false;
		int target = pressTarget;
		pressTarget = 0;
		rev++;
		if (dragging)
		{
			dragging = false;
			if (mod != Modal::None || scr != Screen::List) { velocity = 0; return; }
			if (now - lastMove > 80) velocity = 0;
			// 0이면 tick이 돌지 않으므로 아주 작은 값으로 행에 맞추게 한다
			if (std::fabs(velocity) < 0.12f) velocity = 0.01f;
			velocity = std::max(-3.f, std::min(3.f, velocity));
			return;
		}
		if (!target && mod == Modal::None && scr == Screen::List && !all.empty()) settle();		// 미끄러지는 목록을 짚어 멈춘 경우
		if (target && target == hit(x, y)) tap(target, now);
	}

	void App::tap(int h, int64_t now)
	{
		if (h == HVolume) return;
		if (h >= HStar) { toggleFavorite(all[rows()[h - HStar]].id, now); return; }
		if (h >= HRow)
		{
			setCursor(h - HRow);
			playSelected(now);
			return;
		}
		if (h >= HModal) { modCur = h - HModal; if (mod != Modal::Report) modalPick(modCur, now); return; }
		if (h >= HEmpty) { static const Btn b[4] = {Btn::A, Btn::X, Btn::B, Btn::Start}; press(b[h - HEmpty], now); return; }
		if (h >= HConfirm) { modalPick(h - HConfirm, now); return; }
		if (h == HModalClose) { leave(now); return; }
		if (h >= HLetter) { keyCur = h - HLetter; keysOn = true; typeLetter(keyCur); return; }
		if (h == HErase) { eraseLetter(); return; }
		if (h == HDelete) { openModal(Modal::Delete, now); return; }
		if (h == HFill || h == HVisual) { press(Btn::Up, now); return; }
		if (h == HVisual + 1) { press(Btn::Down, now); return; }
		if (h == HOutput) { outputFromSettings = false; openModal(Modal::Output, now); return; }
		if (h >= HFoot)
		{
			if (h == HFoot) openModal(Modal::Detail, now);
			else if (h == HFoot + 1) screenOff(now);
			else openModal(Modal::Exit, now);
			return;
		}
		if (h >= HKey)
		{
			static const Btn keys[10] = {Btn::L, Btn::Left, Btn::A, Btn::Right, Btn::R, Btn::Select, Btn::X, Btn::Y, Btn::B, Btn::Start};
			press(keys[h - HKey], now);
			return;
		}
		if (h >= HControl)
		{
			if (h == HControl + 3) openModal(Modal::Menu, now);
			else if (!pb.hasChannel()) { say(tr(S::NothingPlaying), now, 1600); heard = Cue::No; }
			else if (h == HControl + 1) toggle(now);
			else step(h == HControl ? -1 : 1, now);
			return;
		}
		if (h == HGroup) { openModal(Modal::Groups, now); return; }
		if (h == HNow) { press(Btn::Select, now); return; }
		if (h >= HTab + 10) { setTab((int)st.tab + (h == HTab + 10 ? -1 : 1), now); return; }
		if (h >= HTab) setTab(h - HTab, now);
	}
}
