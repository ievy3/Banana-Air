#include "json.h"
#include "text.h"
#include <cstdio>
#include <cstdlib>

namespace ba
{
	const Json& Json::operator[](const char* key) const
	{
		static const Json none;
		for (auto& kv : o) if (kv.first == key) return kv.second;
		return none;
	}

	static void quote(std::string& out, const std::string& s)
	{
		out += '"';
		for (unsigned char c : s)
		{
			if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
			else if (c == '\n') out += "\\n";
			else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); out += b; }
			else out += (char)c;
		}
		out += '"';
	}

	std::string Json::dump(int ind) const
	{
		std::string out, pad(ind + 2, ' ');
		switch (type)
		{
		case Null: return "null";
		case Bool: return b ? "true" : "false";
		case Number: return std::to_string((long long)n);
		case String: quote(out, s); return out;
		case Array:
			if (a.empty()) return "[]";
			out = "[\n";
			for (size_t i = 0; i < a.size(); i++) out += pad + a[i].dump(ind + 2) + (i + 1 < a.size() ? ",\n" : "\n");
			return out + std::string(ind, ' ') + "]";
		case Object:
			if (o.empty()) return "{}";
			out = "{\n";
			for (size_t i = 0; i < o.size(); i++)
			{
				out += pad;
				quote(out, o[i].first);
				out += ": " + o[i].second.dump(ind + 2) + (i + 1 < o.size() ? ",\n" : "\n");
			}
			return out + std::string(ind, ' ') + "}";
		}
		return out;
	}

	namespace
	{
		struct Parser
		{
			const std::string& t;
			size_t i = 0;
			void ws() { while (i < t.size() && (t[i] == ' ' || t[i] == '\n' || t[i] == '\r' || t[i] == '\t')) i++; }
			bool lit(const char* w) { std::string s = w; if (t.compare(i, s.size(), s)) return false; i += s.size(); return true; }

			static void utf8(std::string& s, uint32_t c)
			{
				if (c < 0x80) s += (char)c;
				else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); }
				else if (c < 0x10000) { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
				else { s += (char)(0xF0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
			}

			bool hex4(uint32_t& v)
			{
				if (i + 4 > t.size()) return false;
				char* e;
				std::string h = t.substr(i, 4);
				v = (uint32_t)strtoul(h.c_str(), &e, 16);
				i += 4;
				return *e == 0;
			}

			bool string(std::string& s)
			{
				if (i >= t.size() || t[i] != '"') return false;
				for (i++; i < t.size(); )
				{
					char c = t[i++];
					if (c == '"') return true;
					if ((unsigned char)c < 0x20) return false;
					if (c != '\\') { s += c; continue; }
					if (i >= t.size()) return false;
					c = t[i++];
					uint32_t u, lo;
					switch (c)
					{
					case 'n': s += '\n'; break;
					case 't': s += '\t'; break;
					case 'r': s += '\r'; break;
					case 'b': s += '\b'; break;
					case 'f': s += '\f'; break;
					case 'u':
						if (!hex4(u)) return false;
						if (u >= 0xD800 && u < 0xDC00)
						{
							if (!lit("\\u") || !hex4(lo) || lo < 0xDC00 || lo > 0xDFFF) return false;
							u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
						}
						utf8(s, u);
						break;
					case '"': case '\\': case '/': s += c; break;
					default: return false;
					}
				}
				return false;
			}

			bool value(Json& v, int depth)
			{
				if (depth > 20) return false;
				ws();
				if (i >= t.size()) return false;
				char c = t[i];
				if (c == '"') { v.type = Json::String; return string(v.s); }
				if (c == '{' || c == '[')
				{
					bool obj = c == '{';
					char close = obj ? '}' : ']';
					v.type = obj ? Json::Object : Json::Array;
					i++;
					ws();
					if (i < t.size() && t[i] == close) { i++; return true; }
					for (;;)
					{
						std::string key;
						if (obj)
						{
							ws();
							if (!string(key)) return false;
							ws();
							if (!lit(":")) return false;
						}
						Json item;
						if (!value(item, depth + 1)) return false;
						if (obj) v.o.emplace_back(std::move(key), std::move(item));
						else v.a.push_back(std::move(item));
						ws();
						if (i >= t.size()) return false;
						if (t[i] == ',') { i++; continue; }
						if (t[i] == close) { i++; return true; }
						return false;
					}
				}
				if (lit("true")) { v = Json(true); return true; }
				if (lit("false")) { v = Json(false); return true; }
				if (lit("null")) { v = Json(); return true; }
				size_t e = i;
				while (e < t.size() && ((t[e] >= '0' && t[e] <= '9') || t[e] == '-' || t[e] == '+' || t[e] == '.' || t[e] == 'e' || t[e] == 'E')) e++;
				if (e == i) return false;
				std::string num = t.substr(i, e - i);
				char* end;
				v.type = Json::Number;
				v.n = strtod(num.c_str(), &end);
				i = e;
				return *end == 0;
			}
		};
	}

	bool Json::parse(const std::string& text, Json& out)
	{
		Parser p{text};
		out = Json();
		if (!p.value(out, 0)) return false;
		p.ws();
		return p.i == text.size();
	}
}
