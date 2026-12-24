#include "phone.h"
#include "text.h"
#include <cstdlib>

namespace ba
{
	namespace
	{
		constexpr size_t MaxUrl = 4096, MaxName = 200, MaxMine = 300, MaxCard = 2000;

		const char* const Style = R"(<style>
:root{color-scheme:dark}*{box-sizing:border-box}
body{margin:0 auto;max-width:560px;padding:20px 16px 40px;background:#12131c;color:#fff9dd;font:17px/1.5 system-ui,sans-serif}
body:lang(ko){word-break:keep-all;overflow-wrap:anywhere}
h1{font-size:22px;margin:0 0 16px}h2{font-size:18px;margin:0 0 12px}
section{background:#1b1c2a;border-radius:12px;padding:16px;margin:0 0 16px}
label{display:block;margin:0 0 12px}label>span{display:block;color:#b9bccb;font-size:15px;margin-bottom:4px}
input[type=text],input[type=url],textarea{width:100%;font:inherit;padding:11px 12px;color:inherit;background:#12131c;border:1px solid #5a6172;border-radius:8px}
input[type=file]{width:100%;font:inherit;font-size:15px}textarea{min-height:110px;font-size:16px}
:focus-visible{outline:3px solid #ffdf17;outline-offset:2px}
.kind{display:flex;gap:10px;border:0;margin:0 0 12px;padding:0}.kind label{flex:1;display:flex;align-items:center;gap:8px;margin:0;padding:10px 12px;border:1px solid #5a6172;border-radius:8px}
input[type=radio]{width:20px;height:20px;margin:0;accent-color:#ffb92a}
button{width:100%;min-height:48px;font:inherit;font-weight:600;color:#12131c;background:#ffb92a;border:0;border-radius:8px}
ul{list-style:none;margin:0;padding:0}li{border-top:1px solid #343849;padding:10px 0;overflow-wrap:anywhere}li small{display:block;color:#b9bccb}
summary{color:#ffb92a;padding:8px 0;cursor:pointer}summary h2{display:inline;color:#fff9dd}summary~ul{margin-top:12px}
.ask{position:relative;margin-top:8px}.ask summary,.ask button{display:flex;align-items:center;justify-content:center;width:calc(50% - 5px);min-height:3em;padding:2px 8px;font-weight:600;line-height:1.25;text-align:center;border-radius:8px}
.ask summary{border:1px solid #5a6172;list-style:none}.ask summary::-webkit-details-marker{display:none}.ask button{position:absolute;top:0;right:0;background:#ff9d7a}
.ask .no,.ask[open] .yes{display:none}.ask[open] .no{display:inline}.ask[open] summary{color:#fff9dd}
.sr{position:absolute;width:1px;height:1px;overflow:hidden;clip-path:inset(50%);white-space:nowrap}button:active,summary:active{opacity:.7}
.note{border-radius:12px;padding:14px 16px;margin:0 0 16px;font-weight:600;color:#12131c;background:#3df6ee;overflow-wrap:anywhere}.bad{background:#ff9d7a}
.go{margin-top:8px}.go button{color:#fff9dd;background:none;border:1px solid #5a6172}
.foot{color:#b9bccb;font-size:15px;margin:0}
</style>)";

		std::string cut(const std::string& s, size_t max)	// 글자 경계에서 자른다
		{
			size_t i = 0, end = 0;
			for (size_t n = 0; i < s.size() && n < max; n++) { nextCodepoint(s, i); end = i; }
			return s.substr(0, end);
		}

		std::string top(const char* more = "")
		{
			static const char* const code[] = {"en", "zh-CN", "ko"};
			return std::string("<!DOCTYPE html><html lang=\"") + code[(int)lang()] + "\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>"
				+ htmlText(tr(S::WebTitle)) + "</title>" + more + Style + "</head><body><h1>" + htmlText(tr(S::WebTitle)) + "</h1>";
		}

		std::string form(const std::string& code, const char* action)
		{
			return "<form method=\"post\" enctype=\"multipart/form-data\" action=\"/" + code + "/" + action + "\">";
		}

		const std::string& field(const std::map<std::string, std::string>& f, const char* name)
		{
			static const std::string none;
			auto it = f.find(name);
			return it == f.end() ? none : it->second;
		}

		std::string kinds(bool radio)
		{
			auto one = [&](const char* v, S s, bool on) {
				return std::string("<label><input type=\"radio\" name=\"kind\" value=\"") + v + "\"" + (on ? " checked" : "") + ">" + htmlText(tr(s)) + "</label>";
			};
			return "<fieldset class=\"kind\">" + one("tv", S::TabTv, !radio) + one("radio", S::TabRadio, radio) + "</fieldset>";
		}

		std::string text(const char* type, const char* name, S label, const std::string& value, const char* more = "")
		{
			return "<label><span>" + htmlText(tr(label)) + "</span><input type=\"" + type + "\" name=\"" + name + "\" value=\"" + htmlText(value) + "\" autocomplete=\"off\" " + more + "></label>";
		}

		// 누르면 그 자리가 "취소 | 지우기"로 바뀌고, 지우기를 눌러야 지운다. 새 버튼이 아래로 펼쳐지면 화면 밖에 생겨 반응이 없어 보인다.
		// 처음 버튼 자리에는 취소가 오므로 잇달아 두 번 눌러도 지워지지 않는다
		std::string ask(S what, const std::string& inside, const std::string& name = "")
		{
			// 화면을 읽어 주는 기능에는 어느 채널인지도 알린다. 접힌 버튼에 글로 넣으면 '페이지에서 찾기'가 저절로 펼치므로 속성으로 적는다
			std::string yes = htmlText(tr(what)), of = name.empty() ? "" : "<span class=\"sr\"> · " + htmlText(name) + "</span>";
			std::string label = name.empty() ? "" : " aria-label=\"" + yes + " · " + htmlText(name) + "\"";
			return "<details class=\"ask\"><summary><span class=\"yes\">" + yes + of + "</span><span class=\"no\">" + htmlText(tr(S::Cancel)) + of + "</span></summary>" + inside + "<button" + label + ">" + yes + "</button></form></details>";
		}

		// 복사할 때 딸려 오는 보이지 않는 빈칸을 뺀다
		std::string clean(std::string s)
		{
			for (const char* x : {"\xE2\x80\x8B", "\xEF\xBB\xBF", "\xE2\x81\xA0"}) for (size_t i; (i = s.find(x)) != std::string::npos;) s.erase(i, 3);
			for (size_t i; (i = s.find("\xC2\xA0")) != std::string::npos;) s.replace(i, 2, " ");
			return trim(s);
		}

		bool goodPort(const std::string& host)		// 이름, 이름:번호, [IPv6]:번호
		{
			size_t c = host.rfind(':'), v6 = host.rfind(']');
			if (c == std::string::npos || (v6 != std::string::npos && c < v6)) return true;
			std::string n = host.substr(c + 1);
			return n.size() <= 5 && n.find_first_not_of("0123456789") == std::string::npos && atoi(n.c_str()) <= 65535;
		}

		std::string hostOf(const std::string& url)
		{
			size_t at = url.find("://") + 3;
			std::string h = url.substr(at, url.find_first_of("/?#", at) - at);
			return h.substr(h.rfind('@') + 1);
		}

		// 이름이 없는 채널은 번호로 부르는데, 하나를 지우면 번호가 당겨져 지운 이름이 그대로 남은 것처럼 보인다. 서버 이름을 함께 적어 가린다
		std::string title(const Channel& c) { return c.name.empty() ? c.label() + " (" + hostOf(c.url) + ")" : c.label(); }

		std::string sayer(const std::string& note, bool good)
		{
			return note.empty() ? "" : std::string("<p role=\"status\" class=\"note") + (good ? "" : " bad") + "\">" + htmlText(note) + "</p>";
		}

		// 그대로는 쓸 수 없지만 무엇을 넣으려 했는지 알 수 있으면 고친 주소, 아니면 빈 값
		std::string repaired(const std::string& s)
		{
			std::string found;
			for (size_t p = 0; p < s.size();)		// "방송국 https://..."처럼 다른 말과 함께 붙여넣은 것
			{
				size_t e = s.find_first_of(" \t\r\n", p);
				std::string w = s.substr(p, e == std::string::npos ? e : e - p), low = lower(w.substr(0, 8));
				if (startsWith(low, "http://") || startsWith(low, "https://")) { if (!found.empty()) return ""; found = w; }
				if (e == std::string::npos) break;
				p = e + 1;
			}
			if (found.empty())
			{
				std::string h = s.substr(0, s.find_first_of("/?#"));
				size_t dot = h.find('.'), colon = h.find(':');
				if (dot == std::string::npos || !dot || h.back() == '.' || h.find('@') != std::string::npos || colon != h.rfind(':') || !goodPort(h)) return "";
				// 번호로 된 주소나 따로 정한 포트는 대개 http다. 맞는지는 사용자가 보고 정한다
				std::string port = colon == std::string::npos ? "" : h.substr(colon + 1), name = h.substr(0, colon);
				bool plain = (!port.empty() && port != "443" && port != "8443") || name.find_first_not_of("0123456789.") == std::string::npos;
				found = (plain ? "http://" : "https://") + s;
			}
			return urlProblem(found) == S::None && goodPort(hostOf(found)) ? found : "";
		}

		// 맞는 데까지의 길이가 응답 시간에 드러나지 않게 끝까지 비교한다
		bool same(const std::string& a, const std::string& b)
		{
			unsigned d = a.size() != b.size();
			for (size_t i = 0; i < a.size() && i < b.size(); i++) d |= (unsigned char)a[i] ^ (unsigned char)b[i];
			return !d;
		}
	}

	std::string PhonePage::page(const App& app, const std::string& code, const Fields& keep) const
	{
		std::string h = top() + sayer(note, good);
		h += "<section><h2>" + htmlText(tr(S::WebOne)) + "</h2>" + form(code, "add") + kinds(radio)
			// type="url"이면 https://가 빠진 주소를 브라우저가 까닭 없이 막는다. 예시도 "https://"만 적으면 이미 적힌 것처럼 보인다
			+ text("text", "url", S::WebAddress, field(keep, "url"), "required placeholder=\"https://example.com/live.m3u8\" inputmode=\"url\" autocapitalize=\"none\" autocorrect=\"off\" spellcheck=\"false\"")
			+ text("text", "name", S::WebName, field(keep, "name")) + text("text", "group", S::WebGroup, field(keep, "group"))
			+ "<button>" + htmlText(tr(S::WebAdd)) + "</button></form></section>";
		h += "<section><h2>" + htmlText(tr(S::WebList)) + "</h2>" + form(code, "list") + kinds(radio)
			+ "<label><span>" + htmlText(tr(S::WebFile)) + "</span><input type=\"file\" name=\"file\"></label><label><span>" + htmlText(tr(S::WebPaste))
			+ "</span><textarea name=\"text\" autocapitalize=\"none\" spellcheck=\"false\" placeholder=\"#EXTM3U\">" + htmlText(field(keep, "text")) + "</textarea></label><button>" + htmlText(tr(S::WebAddList)) + "</button></form></section>";
		// 무엇이 이미 있는지 보고 넣을 수 있게, 카드의 파일에 있던 채널도 보여 준다. 그 파일은 바꾸지 않으므로 지우기는 없다
		std::string mine, card;
		size_t mines = 0, cards = 0;
		for (auto& c : app.channels())
		{
			if (c.list) continue;		// 받은 목록은 채널이 만 개를 넘기도 해서 목록 단위로만 보여 준다
			bool added = app.isAdded(c);
			if (++(added ? mines : cards) > (added ? MaxMine : MaxCard)) continue;
			std::string row = "<li>" + htmlText(added ? title(c) : c.label()) + "<small>" + htmlText(std::string(tr(c.kind == Kind::TV ? S::TabTv : S::TabRadio)) + " · " + c.groupLabel()) + "</small>";
			if (added) mine += row + ask(S::Delete, form(code, "delete") + "<input type=\"hidden\" name=\"id\" value=\"" + htmlText(c.id) + "\">", title(c)) + "</li>";
			else card += row + "</li>";
		}
		auto more = [](size_t n, size_t max) { return n > max ? "<p>" + htmlText(tr(S::WebMore, (int)(n - max))) + "</p>" : ""; };
		if (mines)
			h += "<section><h2>" + htmlText(tr(S::WebMine, (int)mines)) + "</h2><ul>" + mine + "</ul>" + more(mines, MaxMine) + (mines > 1 ? ask(S::WebClear, form(code, "clear")) : "") + "</section>";
		if (!app.lists().empty())
		{
			h += "<section><h2>" + htmlText(tr(S::WebLists, (int)app.lists().size())) + "</h2><ul>";
			for (auto& l : app.lists())
			{
				std::string id = "<input type=\"hidden\" name=\"id\" value=\"" + std::to_string(l.id) + "\">", name = htmlText(l.label());
				h += "<li>" + name + "<small>" + htmlText(std::string(tr(l.kind == Kind::TV ? S::TabTv : S::TabRadio)) + " · " + tr(S::ChannelCount, app.listSize(l.id))) + "</small><div class=\"go\">"
					+ form(code, "refresh") + id + "<button aria-label=\"" + htmlText(tr(S::Refresh)) + " · " + name + "\">" + htmlText(tr(S::Refresh)) + "</button></form></div>" + ask(S::ListDelete, form(code, "drop") + id, l.label()) + "</li>";
			}
			h += "</ul></section>";
		}
		if (cards)		// 많으면 접어 둔다
			h += std::string("<section><details") + (cards <= 30 ? " open" : "") + "><summary><h2>" + htmlText(tr(S::WebCard, (int)cards)) + "</h2></summary><p class=\"foot\">" + htmlText(tr(S::WebCardNote))
				+ "</p><ul>" + card + "</ul>" + more(cards, MaxCard) + "</details></section>";
		return h + "<p class=\"foot\">" + htmlText(tr(S::WebNote)) + "</p></body></html>";
	}

	std::string PhonePage::waiting(const App& app, const std::string& code) const
	{
		std::string h = top("<meta http-equiv=\"refresh\" content=\"2\">") + sayer(note, good);
		return h + "<section><h2>" + htmlText(app.incoming().label()) + "</h2><p role=\"status\">" + htmlText(tr(S::WebGetting, app.progress())) + "</p><div class=\"go\">" + form(code, "stop") + "<button>" + htmlText(tr(S::ListStop))
			+ "</button></form></div></section><p class=\"foot\">" + htmlText(tr(S::WebStays)) + "</p></body></html>";
	}

	bool PhonePage::get(App& app, Fields& f, const std::string& url, const std::string& name, int64_t now, const Channel* one)
	{
		// 추가를 두 번 누르면 같은 주소가 또 온다. 받고 있는 목록이면 그 결과를 기다리게 한다
		bool ok = (app.importing() && app.incoming().url == url) || app.importList(radio ? Kind::Radio : Kind::TV, url, name, now, one);
		did = ok ? "list: loading" : "list: not started";
		note = ok ? "" : app.imported().text;
		if (ok) { got = true; asked = f; }
		return ok;
	}

	bool PhonePage::addOne(App& app, Fields& f, int64_t now)
	{
		Channel c;
		c.kind = field(f, "kind") == "radio" ? Kind::Radio : Kind::TV;
		c.url = clean(field(f, "url"));
		did = "add: bad address";
		S bad = c.url.size() > MaxUrl || !validUtf8(c.url) ? S::ErrBadAddress : urlProblem(c.url);
		if (bad == S::None && !goodPort(hostOf(c.url))) bad = S::ErrBadAddress;
		if (bad != S::None)
		{
			// 짐작한 주소를 바로 저장하지 않고, 고친 것을 보여 준 뒤 한 번 더 누르게 한다
			std::string fixed = bad == S::ErrBadAddress ? "" : repaired(c.url);
			if (!fixed.empty()) { f["url"] = fixed; note = tr(S::WebFixed, tr(S::WebAdd)); did = "add: asked to confirm"; }
			else note = tr(bad == S::BadNotUrl ? S::BadScheme : bad);
			return false;
		}
		c.name = cut(field(f, "name"), MaxName);
		c.group = cut(field(f, "group"), MaxName);
		if (!validUtf8(c.name)) c.name.clear();
		if (!validUtf8(c.group)) c.group.clear();
		// 목록의 주소면 받아서 목록으로 넣는다. 끝까지 받아 봐야 알므로 결과는 나중에 말한다
		std::string list = listAddress(c.url);
		if (mayBeList(list)) return get(app, f, list, trim(c.name), now, list == c.url ? &c : nullptr);
		c.id = channelId(c.kind, "", c.url);
		App::Added r = app.addChannels({c}, now);
		did = r.error != S::None ? "add: could not save" : r.added || r.updated ? "add: saved" : "add: duplicate";
		if (r.error != S::None) note = tr(r.error);
		else if (r.added || r.updated) note = app.toast();		// 기기에 나오는 것과 같은 말
		else note = tr(S::WebDup, r.names.empty() ? "" : r.names[0]);
		return r.added || r.updated;
	}

	bool PhonePage::addList(App& app, Fields& f, int64_t now)
	{
		const std::string& body = trim(field(f, "file")).empty() ? field(f, "text") : field(f, "file");
		did = "list: empty";
		if (trim(body).empty()) { note = tr(S::WebNoList); return false; }
		std::string only = clean(body);		// 이 칸에 목록의 주소만 붙여넣은 경우
		if (only.size() <= MaxUrl && urlProblem(only) == S::None && goodPort(hostOf(only)) && mayBeList(listAddress(only))) return get(app, f, listAddress(only), "", now, nullptr);
		ParseResult p = parseM3u(body, field(f, "kind") == "radio" ? Kind::Radio : Kind::TV, "");
		// 글자만 읽지 못한 채널은 넣었으므로 오류로 세지 않는다. 오류는 첫 이유를 함께 적는다
		int renamed = 0;
		std::string why;
		for (auto& i : p.issues)
		{
			if (i.reason == S::BadUtf8) renamed++;
			else if (!i.duplicate && why.empty()) why = " (" + tr(S::LineNo, i.line) + ": " + tr(i.reason) + ")";
		}
		if (p.channels.empty())
		{
			std::string one = &body == &field(f, "text") ? only : "", fixed = one.empty() || one.find_first_of("#\n") != std::string::npos ? "" : repaired(one);
			did = fixed.empty() ? "list: no channels" : "list: asked to confirm";
			if (fixed.empty()) note = tr(S::NoReadable) + why;
			else { f["text"] = fixed; note = tr(S::WebFixed, tr(S::WebAddList)); }
			return false;
		}
		App::Added r = app.addChannels(std::move(p.channels), now);
		did = r.error != S::None ? "list: could not save" : r.added + r.updated ? "list: saved" : "list: nothing new";
		if (r.error != S::None) { note = tr(r.error); return false; }
		note.clear();
		auto part = [&](int n, S s) { if (n) note += (note.empty() ? "" : " · ") + tr(s, n); };
		part(r.added, S::PhoneAddedN);
		part(r.updated, S::PhoneUpdatedN);
		auto list = [&](const std::vector<std::string>& names, int n)
		{
			for (size_t i = 0; i < names.size(); i++) note += (i ? ", " : " (") + names[i];
			if (!names.empty()) note += n > (int)names.size() ? " …)" : ")";
		};
		part(r.same, S::WebSame);
		list(r.names, r.same);
		if (r.kept) note += (note.empty() ? "" : " · ") + tr(S::WebKept, std::to_string(r.kept), r.keptFile);
		list(r.keptNames, r.kept);
		part(p.duplicates, S::WebRepeat);
		part(p.errors - renamed, S::Errors);
		note += why;
		if (renamed && r.added + r.updated) note += std::string(" · ") + tr(S::BadUtf8);
		return r.added + r.updated > 0 || (p.errors == renamed && !r.kept);
	}

	HttpReply PhonePage::refuse(int status) const
	{
		HttpReply out;
		out.status = status;
		out.body = top() + "<p>" + htmlText(tr(status == 413 ? S::WebTooBig : S::WebWrongCode)) + "</p></body></html>";
		return out;
	}

	HttpReply PhonePage::answer(App& app, const std::string& code, const HttpRequest& r, int64_t now)
	{
		HttpReply out;
		size_t slash = r.path.find('/', 1);
		std::string key = r.path.empty() ? "" : r.path.substr(1, slash == std::string::npos ? slash : slash - 1), what = slash == std::string::npos ? "" : r.path.substr(slash + 1);
		if (code.empty() || !same(key, code))
		{
			did = r.method == "POST" ? "sent to an old page" : "other address";
			return refuse(404);
		}
		bool reading = r.method == "GET" || r.method == "HEAD";
		did = "page";
		if (reading && what.empty())
		{
			if (app.importing()) { out.body = waiting(app, code); did = "waiting for a list"; return out; }
			if (got)
			{
				good = app.imported().ok;
				note = app.imported().text;
				out.body = page(app, code, good ? Fields() : asked);
			}
			else out.body = page(app, code, {});
			if (r.method == "GET") reset();
			return out;
		}
		out.status = 303;		// 보낸 뒤에는 처음 페이지로 보내서, 새로 고쳐도 두 번 넣지 않게 한다
		out.location = "/" + code;
		if (reading) return out;
		if (r.method != "POST") { out.status = 405; out.location.clear(); return out; }
		Fields f = formFields(r);
		if (f.count("kind")) radio = f["kind"] == "radio";
		if (what == "add") good = addOne(app, f, now);
		else if (what == "list") good = addList(app, f, now);
		else if (what == "stop") { app.cancelImport(now); did = "list: stopped"; }
		else if (what == "refresh" || what == "drop")
		{
			int id = atoi(field(f, "id").c_str());
			for (auto l : app.lists())
			{
				if (l.id != id) continue;
				if (what == "refresh")
				{
					bool was = radio;
					radio = l.kind == Kind::Radio;
					Fields none;
					good = get(app, none, l.url, "", now, nullptr);
					radio = was;
				}
				else
				{
					good = app.dropList(id, now);
					note = tr(good ? S::ListDeleted : S::PhoneCantSave, l.label());
					did = good ? "list: deleted" : "list: could not delete";
				}
				break;
			}
		}
		else if (what == "delete" || what == "clear")
		{
			std::string id = field(f, "id");
			const Channel* c = app.find(id);
			std::string said = what == "clear" ? tr(S::PhoneCleared) : c ? tr(S::PhoneDeleted, title(*c)) : "";
			bool ok = what == "clear" ? app.clearAdded(now) : app.deleteAdded(id, now);
			did = ok ? "deleted" : "delete: nothing done";
			if (ok) { good = true; note = said; if (what == "delete") { goneId = id; goneNote = said; } }
			else if (!said.empty()) { good = false; note = tr(S::PhoneCantSave); }
			else if (!id.empty() && id == goneId) { good = true; note = goneNote; }
		}
		if (!good && (what == "add" || what == "list"))		// 적은 것을 다시 쓰지 않도록 그대로 돌려준다
		{
			if (f["text"].size() > (64 << 10)) f["text"].clear();
			out.status = 200;
			out.location.clear();
			out.body = page(app, code, f);
			reset();
		}
		return out;
	}
}
