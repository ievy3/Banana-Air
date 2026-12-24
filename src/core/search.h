// 채널 이름으로 찾기. 자판에는 이름을 이루는 가장 작은 글자만 있다: 숫자, 로마자, 한글 첫소리.
// 이름도 같은 글자로 바꿔 두고 이어진 부분을 찾는다. "KBS 뉴스"는 KBSㄴㅅ, "央视-1"은 YS1이다.
#pragma once
#include "channel.h"
#include <string>
#include <unordered_set>
#include <vector>

namespace ba
{
	// 이름을 자판의 글자로. 빈칸과 기호는 빼고, 자판으로 칠 수 없는 글자는 U+FFFD로 자리만 남긴다
	std::u32string searchKey(const std::string& name);

	class Search
	{
	public:
		static constexpr int Cols = 10;
		static constexpr size_t Max = 24;		// 칠 수 있는 글자 수

		void open(const std::vector<Channel>& all);
		void close() { *this = Search(); }
		bool type(char32_t c);					// 더 칠 수 없으면 false
		bool erase();
		bool empty() const { return query.empty(); }
		std::string text() const;				// 친 글자, UTF-8
		const std::u32string& keys() const { return board; }	// 왼쪽 위부터 한 줄에 Cols개
		bool korean() const { return hangul; }		// 한글 이름이 있어 자판에 첫소리가 있다
		bool chinese() const { return hanzi; }
		const std::vector<int>& found() const { return hits; }	// 채널 번호. 친 글자로 시작하는 이름이 앞이다
		bool leads(char32_t c) const { return query.size() < Max && next.count(c) > 0; }	// 이 글자를 더 쳐도 찾는 채널이 남는지
	private:
		void run();
		std::vector<std::u32string> names;
		std::u32string board, query;
		std::vector<int> hits;
		std::unordered_set<char32_t> next;
		bool hangul = false, hanzi = false;
	};
}
