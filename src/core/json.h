// 상태 파일에 필요한 만큼의 JSON.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace ba
{
	struct Json
	{
		enum Type { Null, Bool, Number, String, Array, Object } type = Null;
		bool b = false;
		double n = 0;
		std::string s;
		std::vector<Json> a;
		std::vector<std::pair<std::string, Json>> o;	// 적은 순서를 지킨다

		Json() {}
		Json(bool v) : type(Bool), b(v) {}
		Json(int v) : type(Number), n(v) {}
		Json(const char* v) : type(String), s(v) {}
		Json(const std::string& v) : type(String), s(v) {}
		static Json array() { Json j; j.type = Array; return j; }
		static Json object() { Json j; j.type = Object; return j; }

		const Json& operator[](const char* key) const;	// 없으면 Null
		Json& set(const char* key, Json v) { o.emplace_back(key, std::move(v)); return *this; }
		int num(int def) const { return type == Number && n >= -1e9 && n <= 1e9 ? (int)n : def; }
		bool boolean(bool def) const { return type == Bool ? b : def; }
		std::string str(const std::string& def = "") const { return type == String ? s : def; }

		std::string dump(int indent = 0) const;
		static bool parse(const std::string& text, Json& out);
	};
}
