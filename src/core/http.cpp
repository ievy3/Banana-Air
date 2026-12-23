#include "http.h"
#include "text.h"
#include <algorithm>

namespace ba
{
	std::string HttpReply::bytes(bool head) const
	{
		const char* why = status == 200 ? "OK" : status == 303 ? "See Other" : status == 404 ? "Not Found" : status == 405 ? "Method Not Allowed" :
			status == 413 ? "Content Too Large" : "Bad Request";
		std::string s = "HTTP/1.1 " + std::to_string(status) + " " + why + "\r\n";
		if (!location.empty()) s += "Location: " + location + "\r\n";
		// 주소에 일회용 번호가 들어 있어 남기거나 밖으로 알리지 않게 하고, 스크립트와 다른 곳의 자료는 모두 막는다
		s += "Content-Type: text/html; charset=utf-8\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\nCache-Control: no-store\r\n"
			"Referrer-Policy: no-referrer\r\nX-Content-Type-Options: nosniff\r\n"
			"Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; form-action 'self'; base-uri 'none'; frame-ancestors 'none'\r\n\r\n";
		return head ? s : s + body;
	}

	HttpReader::State HttpReader::readHead(size_t end)
	{
		size_t eol = head.find("\r\n"), a = head.find(' '), b = a == std::string::npos ? a : head.find(' ', a + 1);
		if (b == std::string::npos || b > eol || head.compare(b + 1, 7, "HTTP/1.") != 0) return fail(400);
		req.method = head.substr(0, a);
		req.path = head.substr(a + 1, b - a - 1);
		req.path = req.path.substr(0, req.path.find_first_of("?#"));
		bool sized = false;
		for (size_t p = eol + 2; p < end; )
		{
			size_t e = head.find("\r\n", p), colon = head.find(':', p);
			if (colon == std::string::npos || colon > e) return fail(400);
			std::string key = lower(head.substr(p, colon - p)), val = trim(head.substr(colon + 1, e - colon - 1));
			p = e + 2;
			if (key == "content-type") req.type = val;
			else if (key == "transfer-encoding") return fail(400);
			else if (key == "expect") expects = lower(val) == "100-continue";
			else if (key == "content-length")
			{
				if (sized || val.empty() || val.find_first_not_of("0123456789") != std::string::npos) return fail(400);
				if (val.size() > 9 || (want = std::stoul(val)) > MaxBody) return fail(413);
				sized = true;
			}
		}
		if (req.method == "POST" && !sized) return fail(400);
		inBody = true;
		req.body = head.substr(end + 4);
		head.clear();
		if (req.body.size() < want) return st = More;
		req.body.resize(want);
		expects = false;
		return st = Done;
	}

	HttpReader::State HttpReader::feed(const char* p, size_t n)
	{
		if (st != More) return st;
		if (!inBody)
		{
			size_t from = head.size() < 3 ? 0 : head.size() - 3;
			head.append(p, n);
			// https로 연 브라우저의 첫 바이트는 글자가 아니다. 기다리지 않고 바로 답해서 오류가 보이게 한다
			if (!head.empty() && (head[0] < 'A' || head[0] > 'Z')) return fail(400);
			size_t end = head.find("\r\n\r\n", from);
			if (end == std::string::npos ? head.size() > MaxHead : end > MaxHead) return fail(400);
			return end == std::string::npos ? st : readHead(end);
		}
		req.body.append(p, std::min(n, want - req.body.size()));
		return st = req.body.size() < want ? More : Done;
	}

	std::map<std::string, std::string> formFields(const HttpRequest& r)
	{
		std::map<std::string, std::string> out;
		size_t at = lower(r.type).find("boundary=");
		if (!startsWith(lower(r.type), "multipart/form-data") || at == std::string::npos) return out;
		std::string mark = r.type.substr(at + 9);
		if (!mark.empty() && mark[0] == '"') mark = mark.substr(1, mark.find('"', 1) - 1);
		else mark = trim(mark.substr(0, mark.find(';')));
		if (mark.empty() || mark.size() > 70) return out;
		mark = "\r\n--" + mark;
		const std::string& b = r.body;
		if (b.compare(0, mark.size() - 2, mark, 2, std::string::npos) != 0) return out;
		for (size_t p = mark.size() - 2; b.compare(p, 2, "\r\n") == 0;)		// 마지막 경계 뒤에는 --가 온다
		{
			size_t head = b.find("\r\n\r\n", p), end = head == std::string::npos ? head : b.find(mark, head + 2);
			if (end == std::string::npos) break;
			std::string h = b.substr(p, head - p), low = lower(h);
			size_t n = low.find(" name=\"");
			if (n != std::string::npos)
			{
				std::string& v = out[h.substr(n + 7, h.find('"', n + 7) - n - 7)];
				if (v.empty() && end >= head + 4) v = b.substr(head + 4, end - head - 4);
			}
			p = end + mark.size();
		}
		return out;
	}

	std::string htmlText(const std::string& s)
	{
		std::string o;
		for (char c : s)
			switch (c)
			{
			case '&': o += "&amp;"; break;
			case '<': o += "&lt;"; break;
			case '>': o += "&gt;"; break;
			case '"': o += "&quot;"; break;
			case '\'': o += "&#39;"; break;
			default: o += c;
			}
		return o;
	}
}
