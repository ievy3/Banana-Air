// FFmpeg로 주소를 여는 곳이 함께 쓰는 제한: http와 https만, 인증서 검증, 응답 없는 연결 끊기.
#pragma once
#include "core/playback.h"
#include <cstdarg>

struct AVDictionary;

namespace ba
{
	extern const char* const Protocols;
	extern thread_local bool* tlsTrouble;		// 이 스레드의 연결에서 인증서 문제가 나면 참으로 바꿀 곳
	void netLog(void* ctx, int level, const char* fmt, va_list args);	// FFmpeg의 기록을 받는다
	bool allowedUrl(const char* url);
	std::string plainScheme(const std::string& url);	// HTTPS://를 https://로
	void netOptions(const std::string& caFile, const Channel& ch, AVDictionary** o);
	Err netError(int averror);
}
