// 휴대폰 페이지에 필요한 만큼의 HTTP. 소켓을 모르고, 받은 바이트를 읽고 보낼 바이트를 만든다.
#pragma once
#include <map>
#include <string>

namespace ba
{
	struct HttpRequest { std::string method, path, type, body; };	// path에는 ? 뒤가 없다

	struct HttpReply
	{
		int status = 200;
		std::string body, location;	// location이 있으면 그 주소로 보낸다
		std::string bytes(bool head = false) const;
	};

	class HttpReader
	{
	public:
		static constexpr size_t MaxHead = 16 << 10, MaxBody = 4 << 20;
		enum State { More, Done, Failed };
		State feed(const char* p, size_t n);
		State state() const { return st; }
		int error() const { return err; }			// Failed일 때의 상태 번호
		bool takeContinue() { bool c = expects; expects = false; return c; }	// 본문을 보내도 되는지 묻는 요청이면 한 번 참
		const HttpRequest& request() const { return req; }
	private:
		State fail(int status) { err = status; return st = Failed; }
		State readHead(size_t end);
		HttpRequest req;
		std::string head;
		size_t want = 0;
		State st = More;
		int err = 0;
		bool inBody = false, expects = false;
	};

	// multipart/form-data의 이름과 값. 같은 이름이 여럿이면 비어 있지 않은 첫 값을 쓴다
	std::map<std::string, std::string> formFields(const HttpRequest& r);
	std::string htmlText(const std::string& s);		// 태그와 속성 안에 그대로 넣어도 되는 글
}
