#include "app.h"
#include "text.h"
#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace ba
{
	App::App(IPlayer& p, Storage& s) : storage(s), player(p), pb(p)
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
		pb.onError = [this](const Channel&, Err, bool retrying) {
			if (!retrying) off = PanelsOff::None;	// 끝난 방송의 안내는 보여야 한다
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
		if (st.startTab >= 0) st.tab = (Tab)st.startTab;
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
		}
		if (damaged) say(tr(S::DamagedState), now, 4000);
		else if (!canWrite) say(tr(S::NotWritable), now, 4000);
	}

	namespace
	{
		struct Source { const char* file; Kind kind; bool phone; };
		constexpr Source sources[] = {{"tv.m3u", Kind::TV, false}, {"phone-tv.m3u", Kind::TV, true}, {"radio.m3u", Kind::Radio, false}, {"phone-radio.m3u", Kind::Radio, true}};
	}

	void App::reload(int64_t now, bool first)
	{
		ParseResult next[Files];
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
		if (!first && !all.empty() && (!failed.empty() || missing == Files))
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
		bool was = !all.empty();
		int count[2] = {};
		all.clear();
		byId.clear();
		for (auto& p : parts)
			for (auto& c : p.channels)
			{
				// 휴대폰에서 넣은 뒤 tv.m3u에도 적은 채널은 앞의 것만 쓴다
				if (!byId.emplace(c.id, (int)all.size()).second) continue;
				all.push_back(c);
				all.back().number = ++count[(int)c.kind];
			}
		// 처음 읽거나 빈 상태에서 채널이 생겼을 때, 한쪽 목록만 있으면 그 탭을 연다
		if (first || !was)
		{
			if (st.tab == Tab::TV && !count[0] && count[1]) st.tab = Tab::Radio;
			else if (st.tab == Tab::Radio && !count[1] && count[0]) st.tab = Tab::TV;
		}
		// 나오고 있는 방송은 끊지 않고, 다시 연결할 때 새 주소를 쓰게 한다
		if (const Channel* c = pb.hasChannel() ? find(pb.channel().id) : nullptr) pb.update(*c);
		rebuild();
		rev++;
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
			if (!old) { add[file] += entry; r.added++; }
			else
			{
				// 휴대폰에서 넣은 채널은 새 주소와 이름으로 바꾼다. 비워 둔 이름과 그룹은 전의 것을 둔다
				if (c.name.empty()) c.name = old->name;
				if (c.group.empty()) c.group = old->group;
				if (!isAdded(*old) && c.url != old->url) { r.kept++; r.keptFile = old->file; known(r.keptNames, *old); continue; }
				if (!isAdded(*old) || (c.url == old->url && c.name == old->name && c.group == old->group)) { r.same++; known(r.names, *old); continue; }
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
		std::string name = c->label(), text;
		int file = 0;
		while (c->file != sources[file].file) file++;
		if (readFile(storage.path(sources[file].file), text) != ReadResult::Ok) { say(tr(S::PhoneCantSave), now, 4000); return false; }
		if (!savePhone(file, editEntries(text, sources[file].kind, {{id, ""}}))) { say(tr(S::PhoneCantSave), now, 4000); return false; }
		adopt(false);
		for (auto* v : {&st.favorites, &st.recent}) v->erase(std::remove(v->begin(), v->end(), id), v->end());
		rebuild();
		if (all.empty()) pb.stop();		// 빈 화면에는 정지 버튼이 없다
		say(tr(S::PhoneDeleted, name), now);
		dirty(now);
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

	void App::focus(const std::string& id)
	{
		const Channel* c = find(id);
		if (!c) return;
		int t = (int)c->kind;
		remember();
		st.tab = (Tab)t;
		if (!st.tabs[t].group.empty() && groupLabel(st.tabs[t].group) != c->groupLabel()) st.tabs[t].group.clear();
		st.tabs[t].id = id;
		rebuild();
		dirty(lastTick);
	}

	void App::rebuild()
	{
		for (int t = 0; t < TabCount; t++)
		{
			std::vector<int> v;
			auto collect = [&](const std::string& group) {
				v.clear();
				std::string want = groupLabel(group);
				auto add = [&](int i) { if (group.empty() || all[i].groupLabel() == want) v.push_back(i); };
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

	std::vector<Group> App::groups() const
	{
		std::vector<Group> g{{"", tr(S::GroupAll), 0}};
		int t = (int)st.tab;
		auto add = [&](const Channel& c) {
			g[0].count++;
			// 그룹이 없는 채널은 '기타'라는 이름의 그룹과 한 줄로 합친다
			std::string key = c.group.empty() ? NoGroup : c.group, name = c.groupLabel();
			for (size_t i = 1; i < g.size(); i++)
				if (g[i].name == name) { g[i].count++; if (key == NoGroup) g[i].key = key; return; }
			g.push_back({key, name, 1});
		};
		if (t <= (int)Tab::Radio) { for (auto& c : all) if ((int)c.kind == t) add(c); }
		else for (auto& id : t == (int)Tab::Favorites ? st.favorites : st.recent) if (const Channel* c = find(id)) add(*c);
		return g;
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
		orderAll = st.tab <= Tab::Radio && group().empty();
		dirty(now);
	}

	void App::playSelected(int64_t now)
	{
		if (rows().empty()) return;
		const Channel& c = all[rows()[cursor()]];
		// 이미 나오고 있는 방송이면 다시 연결하지 않고 재생 화면으로만 간다. 아직 안 나오는데 주소가 바뀌었으면 새 주소로 연결한다
		if (!(isCurrent(c) && pb.active() && (pb.state() == PlayState::Playing || pb.opened() == c.url))) startPlaying(c, now);
		scr = Screen::Player;
		heard = Cue::Ok;
		rev++;
	}

	bool App::canStep() const { return pb.hasChannel() && orderCount() > 1; }
	int App::orderCount() const { return pb.orderCount([this](const std::string& id) { return find(id) != nullptr; }); }
	int App::orderIndex() const { return pb.orderIndex([this](const std::string& id) { return find(id) != nullptr; }); }

	void App::step(int dir, int64_t now)
	{
		std::string id = pb.neighbor(dir, [this](const std::string& i) { return find(i) != nullptr; });
		if (id.empty()) { say(tr(pb.hasChannel() ? S::NoStep : S::NothingPlaying), now, 1600); heard = Cue::No; return; }
		pb.again(Channel(*find(id)), now);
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
		}
		rev++;
	}

	void App::setVolume(int v, int64_t now)
	{
		v = std::max(0, std::min(100, v));
		showVolume(false, v, now);
		if (v == st.volume) return;
		st.volume = v;
		player.setVolume(v);
		dirty(now);
	}

	void App::showVolume(bool device, int percent, int64_t now)
	{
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
			v = {std::string(tr(S::SetLanguage)) + "\t" + langName(st.lang),
				std::string(tr(S::SetStartTab)) + "\t" + tr(st.startTab < 0 ? S::LastTab : tabName(st.startTab)),
				std::string(tr(S::SetWaves)) + "\t" + tr(st.waves ? S::On : S::Off),
				std::string(tr(S::SetTheme)) + "\t" + tr(themeName(st.theme)),
				std::string(tr(S::SetSounds)) + "\t" + (st.menuSounds ? std::to_string(st.menuSounds) + "%" : tr(S::Off)),
				std::string(tr(S::SetSleep)) + "\t" + (sleepStep ? tr(S::Minutes, SleepMinutes[sleepStep]) : tr(S::Off)),
				tr(S::TitleCredits)};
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
			phoneNew.clear();
		}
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
			auto g = groups();
			for (size_t i = 1; i < g.size(); i++) if (!group().empty() && g[i].name == groupName()) modCur = (int)i;
			modTop = std::max(0, modCur - lay::ModalRows + 1);
		}
		touching = dragging = false;
		pressTarget = 0;
		velocity = 0;
		rev++;
	}

	void App::closeModal()
	{
		if (mod == Modal::Phone)
		{
			// 방금 넣은 채널을 바로 고를 수 있게 목록의 그 자리로. 다시 지운 것은 건너뛴다
			while (!phoneNew.empty() && !find(phoneNew.back())) phoneNew.pop_back();
			if (!phoneNew.empty()) { scr = Screen::List; focus(phoneNew.back()); }
			phoneUrl.clear();
			phoneNew.clear();
		}
		if (mod == Modal::Search) look.close();
		mod = Modal::None;
		heard = Cue::Back;
		detailSet = false;
		rev++;
	}

	// wrap: A나 터치는 한 방향뿐이라 끝에서 처음으로 돌아간다. 음량은 ← →로는 양 끝에서 멈춘다
	void App::changeSetting(int i, int dir, bool wrap, int64_t now)
	{
		if (i == 0)
		{
			remember();
			st.lang = (Lang)(((int)st.lang + dir + LangCount) % LangCount);
			setLang(st.lang);
			toastText.clear();
			rebuild();	// 그룹이 없는 채널을 묶는 이름이 바뀐다
		}
		else if (i == 1) st.startTab = (st.startTab + 1 + dir + TabCount + 1) % (TabCount + 1) - 1;
		else if (i == 2) st.waves = !st.waves;
		else if (i == 3) st.theme = (ThemeId)(((int)st.theme + dir + ThemeCount) % ThemeCount);
		else if (i == SoundsRow)
		{
			int step = st.menuSounds / SoundStep + dir, last = 100 / SoundStep;
			int v = SoundStep * (wrap && step > last ? 0 : std::max(0, std::min(step, last)));
			if (v == st.menuSounds) return;
			st.menuSounds = v;
		}
		else if (i == SleepRow)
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
			else if (i == 2) openModal(Modal::Phone, now);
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
			auto g = groups();
			if (i < 0 || i >= (int)g.size()) return;
			remember();
			st.tabs[(int)st.tab].group = g[i].key;
			rebuild();
			scr = Screen::List;		// 재생 화면에서 골랐다면 거른 목록을 보여 준다
			closeModal();
			heard = Cue::Ok;
			dirty(now);
			break;
		}
		case Modal::Settings:
			if (i == CreditsRow) openModal(Modal::Credits, now);
			else changeSetting(i, 1, true, now);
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
		if (b == Btn::B || (b == Btn::Start && mod == Modal::Menu)) { closeModal(); return; }
		if (mod == Modal::Exit || mod == Modal::Delete)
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
		if (mod == Modal::Credits) { if (b == Btn::A) closeModal(); return; }
		if (mod == Modal::Phone) return;
		if (mod == Modal::Search) { searchButton(b, now); return; }
		int n = (int)modalItems().size();
		int d = b == Btn::Up ? -1 : b == Btn::Down ? 1 : 0;
		if (mod == Modal::Settings && (b == Btn::Left || b == Btn::Right)) { changeSetting(modCur, b == Btn::Left ? -1 : 1, false, now); return; }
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
		if (d)
		{
			int before = modCur;
			modCur = std::max(0, std::min(modCur + d, n - 1));
			if (modCur != before) heard = Cue::Move;
			modTop = std::max(modCur - lay::ModalRows + 1, std::min(modTop, modCur));
			rev++;
		}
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

	void App::button(Btn b, int64_t now)
	{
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
			if (b == Btn::A) openModal(Modal::Phone, now);
			else if (b == Btn::X) reload(now);
			else if (b == Btn::B) back(now);
			else if (b == Btn::Select && pb.hasChannel()) { scr = Screen::Player; heard = Cue::Ok; rev++; }
			return;
		}
		if (b == Btn::B) { back(now); return; }
		if (b == Btn::Y) { openModal(Modal::Groups, now); return; }
		if (scr == Screen::Player)
		{
			int volume = st.volume;
			switch (b)
			{
			case Btn::A: toggle(now); break;
			case Btn::L: step(-1, now); break;
			case Btn::R: step(1, now); break;
			case Btn::Left: setVolume(st.volume - 5, now); break;
			case Btn::Right: setVolume(st.volume + 5, now); break;
			case Btn::X: if (pb.hasChannel()) toggleFavorite(pb.channel().id, now); break;
			case Btn::Select: scr = Screen::List; heard = Cue::Back; rev++; break;
			default: break;
			}
			if (st.volume != volume) heard = Cue::Move;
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
			if (mod == Modal::Exit || mod == Modal::Delete)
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
			if (volumeTouch.has(x, y)) return HVolume;
			for (int i = 0; i < 10; i++) if (key(i).has(x, y)) return HKey + i;
			for (int i = 0; i < 3; i++) if (foot(i).has(x, y)) return HFoot + i;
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
		if (h == HModalClose) { closeModal(); return; }
		if (h >= HLetter) { keyCur = h - HLetter; keysOn = true; typeLetter(keyCur); return; }
		if (h == HErase) { eraseLetter(); return; }
		if (h == HDelete) { openModal(Modal::Delete, now); return; }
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
