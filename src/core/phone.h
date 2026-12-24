// 휴대폰에서 여는 채널 추가 페이지. 요청을 App의 동작으로 옮기고 HTML을 돌려준다.
#pragma once
#include "app.h"
#include "http.h"

namespace ba
{
	class PhonePage
	{
	public:
		// code는 QR 코드의 주소에 든 일회용 번호. 이것이 맞지 않으면 아무것도 알려 주지 않는다
		HttpReply answer(App& app, const std::string& code, const HttpRequest& r, int64_t now);
		HttpReply refuse(int status) const;		// 끝까지 읽지 못한 요청
		void reset() { note.clear(); good = true; got = false; asked.clear(); }
		const char* last() const { return did; }		// 기록에 남길 말. 주소나 채널 이름은 들어가지 않는다
	private:
		typedef std::map<std::string, std::string> Fields;
		std::string page(const App& app, const std::string& code, const Fields& keep) const;
		// 고쳐서 다시 보여 줄 값은 f에 적는다
		std::string waiting(const App& app, const std::string& code) const;		// 목록을 받는 동안의 페이지
		bool addOne(App& app, Fields& f, int64_t now);
		bool addList(App& app, Fields& f, int64_t now);
		bool get(App& app, Fields& f, const std::string& url, const std::string& name, int64_t now, const Channel* one);
		const char* did = "";
		std::string note;		// 방금 한 일의 결과. 다음에 보여 주는 페이지에 한 번 나온다
		std::string goneId, goneNote;		// 마지막에 지운 채널과 그때 한 말. 답을 기다리다 지우기를 또 눌러도 같은 말을 보여 준다
		Fields asked;		// 목록을 받게 한 칸들. 받지 못하면 다시 보여 준다
		bool got = false;		// 목록을 받게 했고 결과를 아직 말하지 않았다
		bool good = true, radio = false;		// radio: 마지막에 고른 종류. 여러 개를 이어서 넣을 때 다시 고르지 않게 한다
	};
}
