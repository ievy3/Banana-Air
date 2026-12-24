// 앱의 새 버전. 깃허브의 릴리스를 보고, 받아서 확인해 두면 다음에 켤 때 packaging/store/put.sh가 제자리에 넣는다.
#pragma once
#include "playback.h"

namespace ba
{
	constexpr const char* Repository = "ievy3/Banana-Air";

	struct Release
	{
		std::string version, url, sha256;	// version은 "0.1.1"
		int size = 0;
	};
	// 릴리스 안내(JSON)에서 이 앱의 설치 ZIP을 찾는다. files로 시작하는 주소만 받는다
	bool parseRelease(const std::string& json, const std::string& files, Release& out);
	int compareVersions(const std::string& a, const std::string& b);	// 0.1.10이 0.1.9보다 크다. 음수, 0, 양수

	enum class UpErr { None, Nothing, Net, Space, Damaged, Unpack };	// Nothing: 받을 수 있는 릴리스가 없다
	const char* upErrKey(UpErr e);		// 기록용

	// 확인과 받기는 화면과 다른 스레드에서 한다. 한 번에 하나만
	class IUpdater
	{
	public:
		struct Result
		{
			UpErr why = UpErr::None;
			Err net = Err::None;		// why가 Net일 때
			Release release;			// 확인했을 때 가장 새로운 것
		};
		virtual ~IUpdater() {}
		virtual std::string installed() const = 0;		// 지금 버전
		virtual bool usable() const = 0;				// 설치 ZIP으로 넣은 앱이고 그 폴더에 쓸 수 있는지
		virtual std::string waiting() const = 0;		// 받아 두어 다음 실행을 기다리는 버전. 없으면 빈 값
		virtual void look() = 0;
		virtual void fetch(const Release& r) = 0;
		virtual bool poll(Result& r) = 0;				// 끝났으면 한 번 참
		virtual int percent() const = 0;
		virtual void cancel() = 0;						// 돌아온 뒤에는 받던 것이 남아 설치되지 않는다
	};
}
