#include "outputs.h"
#include <arpa/inet.h>
#include <chrono>
#include <condition_variable>
#include <fcntl.h>
#include <mutex>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace ba
{
	namespace
	{
		constexpr uint16_t Port = 5353;
		constexpr const char* Group = "224.0.0.251";

		int64_t nowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

		// Questions leave from both sockets. Answers to the first come straight to it, which Wi-Fi delivers more
		// reliably; the second hears what speakers tell everyone. Either may fail without the other
		int openSocket(bool shared)
		{
			int fd = socket(AF_INET, SOCK_DGRAM, 0);
			if (fd < 0) return -1;
			fcntl(fd, F_SETFL, O_NONBLOCK);
			fcntl(fd, F_SETFD, FD_CLOEXEC);
			int one = 1;
			unsigned char ttl = 255;
			setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl);
			sockaddr_in a{};
			a.sin_family = AF_INET;
			a.sin_addr.s_addr = htonl(INADDR_ANY);
			if (shared)
			{
				setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#ifdef SO_REUSEPORT
				setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &one, sizeof one);
#endif
				a.sin_port = htons(Port);
			}
			bool ok = bind(fd, (sockaddr*)&a, sizeof a) == 0;
			if (ok && shared)
			{
				ip_mreq g{};
				g.imr_multiaddr.s_addr = inet_addr(Group);
				ok = setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &g, sizeof g) == 0;
			}
			if (!ok) { close(fd); return -1; }
			return fd;
		}
	}

	struct MdnsBrowser::Impl
	{
		std::mutex m;
		std::condition_variable cv;
		bool on = false, quit = false, fresh = false;
		std::vector<Receiver> list;
		std::thread thread;

		bool wanted() { std::lock_guard<std::mutex> l(m); return on && !quit; }

		void run()
		{
			for (;;)
			{
				{
					std::unique_lock<std::mutex> l(m);
					cv.wait(l, [&] { return on || quit; });
					if (quit) return;
				}
				search();
			}
		}

		void search()
		{
			MdnsList names;
			std::vector<Receiver> last;
			int fd[2] = {-1, -1}, asked = 0;
			sockaddr_in to{};
			to.sin_family = AF_INET;
			to.sin_port = htons(Port);
			to.sin_addr.s_addr = inet_addr(Group);
			for (int64_t next = 0; wanted();)
			{
				int64_t now = nowMs();
				if (now >= next)
				{
					// Often at first, since a packet can get lost, then only to notice changes. Wi-Fi may come up later
					next = now + (asked < 4 ? 700 : 4000);
					asked++;
					names.expire(now);
					for (int i = 0; i < 2; i++) if (fd[i] < 0) fd[i] = openSocket(i);
					for (auto& q : names.questions(now)) for (int f : fd) if (f >= 0) (void)!sendto(f, q.data(), q.size(), 0, (sockaddr*)&to, sizeof to);
				}
				pollfd p[2] = {{fd[0], POLLIN, 0}, {fd[1], POLLIN, 0}};
				::poll(p, 2, 100);
				uint8_t buf[9000];
				for (int f : fd)
					for (int k = 0; f >= 0 && k < 50; k++)
					{
						ssize_t n = recv(f, buf, sizeof buf, 0);
						if (n <= 0) break;
						names.take(buf, (size_t)n, nowMs());
					}
				auto v = names.found();
				if (v == last) continue;
				last = v;
				std::lock_guard<std::mutex> l(m);
				list = std::move(v);
				fresh = true;
			}
			for (int f : fd) if (f >= 0) close(f);
		}
	};

	MdnsBrowser::MdnsBrowser() : d(new Impl) { d->thread = std::thread([this] { d->run(); }); }
	MdnsBrowser::~MdnsBrowser()
	{
		{ std::lock_guard<std::mutex> l(d->m); d->quit = true; }
		d->cv.notify_all();
		d->thread.join();
	}
	void MdnsBrowser::look(bool on)
	{
		{ std::lock_guard<std::mutex> l(d->m); d->on = on; }
		d->cv.notify_all();
	}
	bool MdnsBrowser::poll(std::vector<Receiver>& r)
	{
		std::lock_guard<std::mutex> l(d->m);
		if (!d->fresh) return false;
		d->fresh = false;
		r = d->list;
		return true;
	}
}
