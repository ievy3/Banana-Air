#include "phone_server.h"
#include <algorithm>
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <unistd.h>

namespace ba
{
	namespace
	{
		constexpr int Port = 8090, Ports = 10;
		constexpr size_t MaxConns = 8;
		constexpr int64_t IdleLimit = 15000, TotalLimit = 120000, CloseLimit = 2000;

		std::string localAddress()		// Wi-Fi를 먼저 고르고, 없으면 다른 네트워크
		{
			ifaddrs* list = nullptr;
			if (getifaddrs(&list) != 0) return "";
			std::string best;
			bool wifi = false;
			for (ifaddrs* i = list; i; i = i->ifa_next)
			{
				if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || (i->ifa_flags & IFF_LOOPBACK) || !(i->ifa_flags & IFF_UP) || !(i->ifa_flags & IFF_RUNNING)) continue;
				uint32_t a = ntohl(((sockaddr_in*)i->ifa_addr)->sin_addr.s_addr);
				if (a >> 16 == 0xA9FE) continue;	// 169.254: 주소를 받지 못한 상태
				bool w = !strncmp(i->ifa_name, "wl", 2);
				if (!best.empty() && (wifi || !w)) continue;
				char s[INET_ADDRSTRLEN];
				if (!inet_ntop(AF_INET, &((sockaddr_in*)i->ifa_addr)->sin_addr, s, sizeof s)) continue;
				best = s;
				wifi = w;
			}
			freeifaddrs(list);
			return best;
		}

		std::string newCode()		// 헷갈리는 글자(0 o 1 l i)를 뺀 31자에서 8자
		{
			static const char set[] = "23456789abcdefghjkmnpqrstuvwxyz";
			std::string s;
			while (s.size() < 8)
			{
				unsigned char b;
				if (getrandom(&b, 1, 0) != 1) return "";
				if (b < 31 * 8) s += set[b % 31];
			}
			return s;
		}
	}

	void PhoneServer::open(int64_t now)
	{
		close();
		seen = 0;
		secret = newCode();
		if (secret.empty()) return;
		fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
		if (fd < 0) return;
		int one = 1;
		setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
		bool ok = false;
		for (int i = 0; i <= Ports && !ok; i++)		// 다 쓰이고 있으면 아무 빈 포트나
		{
			sockaddr_in a{};
			a.sin_family = AF_INET;
			a.sin_addr.s_addr = htonl(INADDR_ANY);
			a.sin_port = htons(i < Ports ? Port + i : 0);
			ok = bind(fd, (sockaddr*)&a, sizeof a) == 0 && listen(fd, 16) == 0;
		}
		sockaddr_in a{};
		socklen_t n = sizeof a;
		if (!ok || getsockname(fd, (sockaddr*)&a, &n) != 0) { close(); return; }
		port = ntohs(a.sin_port);
		address = localAddress();
		lookAt = now + 2000;
	}

	void PhoneServer::close()
	{
		for (auto& c : conns) ::close(c->fd);
		conns.clear();
		if (fd >= 0) ::close(fd);
		fd = -1;
		secret.clear();
		address.clear();
	}

	std::string PhoneServer::url() const
	{
		return fd < 0 || address.empty() ? "" : "http://" + address + ":" + std::to_string(port) + "/" + secret;
	}

	bool PhoneServer::serve(Conn& c, int64_t now, const Answer& answer, const Refuse& refuse)
	{
		char buf[32768];
		// 한 번에 읽는 양을 정해 두어 큰 파일이 화면을 붙잡지 않게 한다
		for (int k = 0; k < 16; k++)
		{
			ssize_t n = recv(c.fd, buf, sizeof buf, 0);
			if (n < 0 && errno == EINTR) continue;
			if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
			if (n <= 0) { if (n < 0 || !c.replied || c.closing) return false; break; }
			c.last = now;
			if (c.replied) continue;	// 답한 뒤에 오는 것은 버린다. 다 보낸 뒤에야 답을 보여 주는 브라우저가 있어 끊지는 않는다
			HttpReader::State s = c.in.feed(buf, n);
			if (s == HttpReader::More)
			{
				if (c.in.takeContinue()) c.out += "HTTP/1.1 100 Continue\r\n\r\n";
				continue;
			}
			c.out += s == HttpReader::Done ? answer(c.in.request()).bytes(c.in.request().method == "HEAD") : refuse(c.in.error()).bytes();
			c.replied = true;
		}
		while (c.sent < c.out.size())
		{
			ssize_t n = send(c.fd, c.out.data() + c.sent, c.out.size() - c.sent, MSG_NOSIGNAL);
			if (n < 0 && errno == EINTR) continue;
			if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
			if (n <= 0) return false;
			c.sent += n;
			c.last = now;
		}
		if (c.replied && !c.closing && c.sent == c.out.size())
		{
			// 바로 닫으면 아직 오고 있던 자료 때문에 답이 지워질 수 있다. 상대가 닫을 때까지 잠깐 기다린다
			shutdown(c.fd, SHUT_WR);
			c.closing = true;
			c.last = now;
		}
		return now - c.last < (c.closing ? CloseLimit : IdleLimit) && now - c.born < TotalLimit;
	}

	void PhoneServer::poll(int64_t now, const Answer& answer, const Refuse& refuse)
	{
		if (fd < 0) return;
		if (now >= lookAt) { address = localAddress(); lookAt = now + 2000; }
		for (int k = 0; k < 8; k++)
		{
			int s = accept4(fd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
			if (s < 0) break;
			seen++;
			if (conns.size() >= MaxConns)	// 브라우저가 미리 열어 두고 쓰지 않는 연결부터 밀어낸다
			{
				auto old = std::min_element(conns.begin(), conns.end(), [](auto& a, auto& b) { return a->last < b->last; });
				::close((*old)->fd);
				conns.erase(old);
			}
			conns.emplace_back(new Conn);
			conns.back()->fd = s;
			conns.back()->born = conns.back()->last = now;
		}
		for (size_t i = 0; i < conns.size();)
		{
			if (serve(*conns[i], now, answer, refuse)) { i++; continue; }
			::close(conns[i]->fd);
			conns.erase(conns.begin() + i);
		}
	}
}
