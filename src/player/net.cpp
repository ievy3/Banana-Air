#include "net.h"
#include "core/text.h"
#include <cstdlib>
#include <cstring>
extern "C"
{
#include <libavutil/dict.h>
#include <libavutil/error.h>
#include <libavutil/log.h>
}

namespace ba
{
	const char* const Protocols = "http,https,tcp,tls,crypto";
	thread_local bool* tlsTrouble = nullptr;

	// FFmpeg의 기록에는 방송 주소가 들어 있어서 남기지 않는다. 인증서 문제인지만 알아낸다
	void netLog(void* ctx, int level, const char* fmt, va_list args)
	{
		if (level <= AV_LOG_ERROR && tlsTrouble && strstr(fmt, "certificate")) *tlsTrouble = true;
		static const bool debug = getenv("BA_FFMPEG_LOG") != nullptr;	// 개발할 때만
		if (debug) av_log_default_callback(ctx, level, fmt, args);
	}

	bool allowedUrl(const char* url)
	{
		std::string u = lower(std::string(url).substr(0, 16));
		if (startsWith(u, "crypto+") || startsWith(u, "crypto:")) u = u.substr(7);
		return startsWith(u, "http://") || startsWith(u, "https://");
	}

	std::string plainScheme(const std::string& url)
	{
		size_t colon = url.find("://");
		return colon == std::string::npos ? url : lower(url.substr(0, colon)) + url.substr(colon);	// FFmpeg는 HTTPS://를 모른다
	}

	void netOptions(const std::string& caFile, const Channel& ch, AVDictionary** o)
	{
		av_dict_set(o, "tls_verify", "1", 0);
		if (!caFile.empty()) av_dict_set(o, "ca_file", caFile.c_str(), 0);
		// 화면이 정한 제한(첫 출력 12초, 멈춤 10초)이 먼저다. 이것은 버려진 연결이 남지 않게 하는 안전장치다
		av_dict_set(o, "rw_timeout", "15000000", 0);
		if (ch.agent.empty()) av_dict_set(o, "user_agent", "BananaAir/" BA_VERSION, AV_DICT_DONT_OVERWRITE);
		else av_dict_set(o, "user_agent", ch.agent.c_str(), 0);
		if (!ch.referrer.empty()) av_dict_set(o, "referer", ch.referrer.c_str(), 0);
	}

	Err netError(int e)
	{
		switch (e)
		{
		case AVERROR_HTTP_UNAUTHORIZED: case AVERROR_HTTP_FORBIDDEN: case AVERROR_HTTP_OTHER_4XX: return Err::Denied;
		case AVERROR_HTTP_NOT_FOUND: case AVERROR_HTTP_BAD_REQUEST: return Err::NotFound;
		case AVERROR_INVALIDDATA: case AVERROR_DEMUXER_NOT_FOUND: case AVERROR_DECODER_NOT_FOUND: case AVERROR_STREAM_NOT_FOUND:
		case AVERROR_PATCHWELCOME: case AVERROR_PROTOCOL_NOT_FOUND: case AVERROR(ENOSYS): return Err::Unsupported;
		case AVERROR(EINVAL): case AVERROR(EPERM): return Err::BadAddress;
		case AVERROR_EOF: return Err::Ended;
		case AVERROR(ETIMEDOUT): return Err::Timeout;
		default: return Err::Network;
		}
	}
}
