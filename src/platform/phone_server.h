// 채널 추가 화면이 열려 있는 동안만 같은 네트워크의 접속을 받는다. 기다리지 않는 소켓이라 메인 루프에서 돌아도 화면이 멈추지 않는다.
#pragma once
#include "core/http.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ba
{
	class PhoneServer
	{
	public:
		~PhoneServer() { close(); }
		void open(int64_t now);		// 새 일회용 번호를 만들고 듣기 시작한다
		void close();
		bool isOpen() const { return fd >= 0; }
		int visits() const { return seen; }		// 연 뒤로 들어온 접속 수
		const std::string& code() const { return secret; }
		// 휴대폰으로 열 주소. 네트워크 주소가 없으면 빈 값
		std::string url() const;
		typedef std::function<HttpReply(const HttpRequest&)> Answer;
		typedef std::function<HttpReply(int)> Refuse;		// 읽을 수 없는 요청의 상태 번호를 받는다
		void poll(int64_t now, const Answer& answer, const Refuse& refuse);

	private:
		struct Conn
		{
			int fd = -1;
			HttpReader in;
			std::string out;
			size_t sent = 0;
			bool replied = false, closing = false;
			int64_t born = 0, last = 0;
		};
		bool serve(Conn& c, int64_t now, const Answer& answer, const Refuse& refuse);	// 끝난 연결이면 false
		std::vector<std::unique_ptr<Conn>> conns;
		int fd = -1, port = 0, seen = 0;
		std::string secret, address;
		int64_t lookAt = 0;
	};
}
