#include "update.h"
#include "json.h"
#include "text.h"
#include <algorithm>
#include <cstdlib>

namespace ba
{
	// 파일 이름과 화면에 쓰므로 숫자와 점뿐인 것만 받는다
	static bool plainVersion(const std::string& v)
	{
		auto digit = [](char c) { return c >= '0' && c <= '9'; };
		return !v.empty() && v.size() < 16 && digit(v[0]) && digit(v.back()) && v.find("..") == std::string::npos &&
			std::all_of(v.begin(), v.end(), [&](char c) { return digit(c) || c == '.'; });
	}

	bool parseRelease(const std::string& json, const std::string& files, Release& out)
	{
		Json j;
		if (!Json::parse(json, j) || j["draft"].boolean(false) || j["prerelease"].boolean(false)) return false;
		Release r;
		r.version = j["tag_name"].str();
		if (startsWith(r.version, "v")) r.version.erase(0, 1);
		if (!plainVersion(r.version)) return false;
		for (auto& a : j["assets"].a)
		{
			if (a["name"].str() != "Banana-Air-v" + r.version + "-rgds.zip") continue;
			std::string sum = a["digest"].str();
			r.url = a["browser_download_url"].str();
			r.size = a["size"].num(0);
			if (!startsWith(sum, "sha256:") || sum.size() != 7 + 64 || !startsWith(r.url, files.c_str()) || r.size <= 0 || r.size > 200 << 20) return false;
			r.sha256 = sum.substr(7);
			out = r;
			return true;
		}
		return false;
	}

	int compareVersions(const std::string& a, const std::string& b)
	{
		const char *p = a.c_str(), *q = b.c_str();
		while (*p || *q)
		{
			char *pe, *qe;
			long x = strtol(p, &pe, 10), y = strtol(q, &qe, 10);
			if (x != y) return x < y ? -1 : 1;
			p = *pe ? pe + 1 : pe;
			q = *qe ? qe + 1 : qe;
		}
		return 0;
	}

	const char* upErrKey(UpErr e)
	{
		static const char* const keys[] = {"none", "no release", "network", "no space", "damaged", "could not unpack"};
		return keys[(int)e];
	}
}
