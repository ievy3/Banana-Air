// 채널 목록을 받는 곳. 받기와 받은 뒤의 일은 화면과 다른 스레드에서 하고, 끝났는지는 poll로 묻는다.
#pragma once
#include "playback.h"
#include <functional>

namespace ba
{
	class IFetcher
	{
	public:
		struct Result
		{
			Err err = Err::None;
			bool tooBig = false, binary = false;	// binary: 글이 아니라 방송 자체였다
			std::string text;
		};
		// 다 받으면 받은 스레드에서 부른다. cancel이 돌아온 뒤에는 불리지 않는다
		typedef std::function<void(const std::string& text)> Work;
		virtual ~IFetcher() {}
		virtual void start(const std::string& url, size_t limit, Work work) = 0;	// 받던 것은 그만둔다
		virtual bool poll(Result& r) = 0;		// 끝났으면 한 번 참. text는 비어 있다
		virtual size_t received() const = 0;	// 지금까지 받은 바이트
		virtual void cancel() = 0;
	};
}
