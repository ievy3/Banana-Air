// 새 버전 확인과 받기. 앱 폴더의 .update에 받아 SHA-256을 맞춰 보고 풀어 둔다. 지금 쓰는 파일은 하나도 바꾸지 않는다.
#include "net.h"
#include "player.h"
#include "core/text.h"
#include <atomic>
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
extern "C"
{
#include <libavformat/avformat.h>
#include <libavutil/mem.h>
#include <libavutil/sha.h>
#include <libavutil/time.h>
}

extern char** environ;

namespace ba
{
	namespace
	{
		struct Job
		{
			std::string ca, folder;		// folder는 앱 폴더
			bool test = false;
			Release want;
			std::atomic<bool> stop{false}, done{false};
			std::atomic<int> percent{0};
			std::mutex finishing;		// cancel과 '다 됐다'는 표시가 엇갈리지 않게
			IUpdater::Result result;	// done이 참이 된 뒤에만 읽는다
		};

		std::string firstLine(const std::string& path)
		{
			std::ifstream f(path);
			std::string s;
			std::getline(f, s);
			return trim(s);
		}

		// 셸 없이 실행하고 종료 값을 돌려준다
		int runProgram(std::vector<std::string> words)
		{
			std::vector<char*> argv;
			for (auto& w : words) argv.push_back(&w[0]);
			argv.push_back(nullptr);
			posix_spawn_file_actions_t quiet;
			posix_spawn_file_actions_init(&quiet);
			posix_spawn_file_actions_addopen(&quiet, 0, "/dev/null", O_RDONLY, 0);
			posix_spawn_file_actions_addopen(&quiet, 1, "/dev/null", O_WRONLY, 0);
			posix_spawn_file_actions_adddup2(&quiet, 1, 2);
			pid_t pid;
			int failed = posix_spawnp(&pid, argv[0], &quiet, nullptr, argv.data(), environ), status = 0;
			posix_spawn_file_actions_destroy(&quiet);
			if (failed) return -1;
			while (waitpid(pid, &status, 0) < 0) if (errno != EINTR) return -1;
			return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
		}

		bool writeAll(int fd, const char* p, int n)
		{
			while (n > 0)
			{
				ssize_t k = ::write(fd, p, n);
				if (k < 0 && errno == EINTR) continue;
				if (k <= 0) return false;
				p += k;
				n -= (int)k;
			}
			return true;
		}

		int stopped(void* p) { return ((Job*)p)->stop; }

		// 받은 곳부터 이어 받는다. 끊기면 AVERROR, 카드에 못 쓰면 why에 적는다
		int more(Job& j, int fd, AVSHA* sha, int64_t& got, UpErr& why)
		{
			AVDictionary* o = nullptr;
			netOptions(j.ca, Channel(), &o);
			av_dict_set(&o, "protocol_whitelist", j.test ? Protocols : "https,tls,tcp", 0);
			if (got) av_dict_set_int(&o, "offset", got, 0);
			AVIOInterruptCB cb{stopped, &j};
			AVIOContext* pb = nullptr;
			int r = avio_open2(&pb, j.want.url.c_str(), AVIO_FLAG_READ, &cb, &o);
			av_dict_free(&o);
			if (r < 0) return r;
			char buf[65536];
			while (got < j.want.size && (r = avio_read_partial(pb, (unsigned char*)buf, sizeof buf)) > 0)
			{
				got += r;
				if (got > j.want.size) { why = UpErr::Damaged; break; }
				if (!writeAll(fd, buf, r)) { why = UpErr::Space; break; }
				av_sha_update(sha, (const uint8_t*)buf, r);
				j.percent = (int)(got * 100 / j.want.size);
			}
			avio_closep(&pb);
			return r < 0 ? r : 0;
		}

		UpErr download(Job& j, const std::string& zip, Err& net)
		{
			int fd = open(zip.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
			if (fd < 0) return UpErr::Space;
			AVSHA* sha = av_sha_alloc();
			av_sha_init(sha, 256);
			UpErr why = UpErr::None;
			int64_t got = 0;
			// 기기의 Wi-Fi는 가끔 끊긴다. 조금이라도 더 받았으면 세던 것을 처음으로 돌린다
			for (int tries = 0; got < j.want.size && why == UpErr::None && !j.stop; tries++)
			{
				for (int i = 0; i < std::min(tries, 3) * 10 && !j.stop; i++) av_usleep(100000);
				int64_t before = got;
				bool tls = false;
				tlsTrouble = &tls;
				int r = more(j, fd, sha, got, why);
				tlsTrouble = nullptr;
				net = tls ? Err::Tls : r < 0 && r != AVERROR_EOF ? netError(r) : Err::Network;
				if (got > before) tries = 0;
				else if (tls || net == Err::Denied || net == Err::NotFound || tries >= 6) why = UpErr::Net;
			}
			uint8_t sum[32];
			av_sha_final(sha, sum);
			av_free(sha);
			if (close(fd) && why == UpErr::None) why = UpErr::Space;
			std::string hex;
			for (uint8_t b : sum) for (int v : {b >> 4, b & 15}) hex += "0123456789abcdef"[v];
			return why == UpErr::None && !j.stop && hex != lower(j.want.sha256) ? UpErr::Damaged : why;
		}

		UpErr take(Job& j, const std::string& in, Err& net)
		{
			std::error_code e;
			std::filesystem::remove_all(in, e);
			// ZIP, 푼 것(두 배쯤), 제자리에 넣을 때 커지는 만큼
			struct statvfs fs;
			if (statvfs(j.folder.c_str(), &fs) == 0 && (int64_t)fs.f_bavail * (int64_t)fs.f_frsize < (int64_t)j.want.size * 5) return UpErr::Space;
			if (mkdir(in.c_str(), 0755)) return UpErr::Space;
			std::string zip = in + "/update.zip", app = in + "/store/apps/bananaair";
			UpErr why = download(j, zip, net);
			if (why != UpErr::None || j.stop) return why;
			// ZIP에 한글 파일 이름이 있다. unzip은 로캘에 따라 그 이름을 바꿔 버려서 파이썬을 먼저 쓴다
			if (runProgram({"python3", "-I", "-m", "zipfile", "-e", zip, in}) && runProgram({"unzip", "-q", "-o", zip, "-d", in})) return UpErr::Unpack;
			if (firstLine(app + "/VERSION") != j.want.version || access((app + "/put.sh").c_str(), R_OK)) return UpErr::Unpack;
			unlink(zip.c_str());
			sync();			// 다 됐다는 표시보다 파일이 먼저 카드에 있어야 한다
			// 받을 때의 버전을 적는다. 그 사이에 사용자가 다른 버전을 넣었으면 put.sh가 그것을 둔다
			int fd = open((in + "/ready").c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
			std::string from = firstLine(j.folder + "/VERSION") + "\n";
			bool ok = fd >= 0 && writeAll(fd, from.data(), (int)from.size()) && fsync(fd) == 0;
			if (fd >= 0) ok = close(fd) == 0 && ok;
			return ok ? UpErr::None : UpErr::Space;
		}

		void run(std::shared_ptr<Job> j)
		{
			static std::mutex files;	// 그만둔 받기가 폴더를 비우는 동안 새 받기가 기다린다
			std::lock_guard<std::mutex> l(files);
			if (j->stop) return;
			std::string in = j->folder + "/.update";
			UpErr why = take(*j, in, j->result.net);
			bool keep;
			{
				std::lock_guard<std::mutex> f(j->finishing);
				j->result.why = why;
				keep = why == UpErr::None && !j->stop;
				if (keep) j->done = true;
			}
			if (keep) return;
			std::error_code e;
			std::filesystem::remove_all(in, e);
			j->done = true;
		}

		class Updater : public IUpdater
		{
		public:
			explicit Updater(const std::string& ca) : caFile(ca), looker(makeFetcher(ca))
			{
				const char *d = getenv("BANANA_AIR_APP"), *t = getenv("BANANA_AIR_UPDATE");	// t는 시험할 때만: 릴리스 안내가 있는 주소
				folder = d ? d : "";
				api = t ? std::string(t) + "/latest" : std::string("https://api.github.com/repos/") + Repository + "/releases/latest";
				files = t ? t : std::string("https://github.com/") + Repository + "/releases/download/";
				test = t != nullptr;
			}
			~Updater() override { cancel(); }

			std::string installed() const override { return BA_VERSION; }
			bool usable() const override { return !folder.empty() && !firstLine(folder + "/VERSION").empty() && access(folder.c_str(), W_OK) == 0; }
			std::string waiting() const override
			{
				std::string u = folder + "/.update";
				return folder.empty() || firstLine(u + "/ready").empty() ? "" : firstLine(u + "/store/apps/bananaair/VERSION");
			}

			void look() override
			{
				cancel();
				looking = true;
				found = std::make_shared<Release>();
				looker->start(api, 1 << 20, [to = found, from = files](const std::string& text) { parseRelease(text, from, *to); });
			}

			void fetch(const Release& r) override
			{
				cancel();
				job = std::make_shared<Job>();
				job->ca = caFile;
				job->folder = folder;
				job->test = test;
				job->want = r;
				std::thread(run, job).detach();
			}

			bool poll(Result& r) override
			{
				IFetcher::Result f;
				if (looking && looker->poll(f))
				{
					looking = false;
					r = Result();
					r.net = f.err;
					r.release = *found;
					r.why = f.err == Err::NotFound || (f.err == Err::None && found->version.empty()) ? UpErr::Nothing : f.err != Err::None ? UpErr::Net : UpErr::None;
					return true;
				}
				if (!job || !job->done) return false;
				r = job->result;
				r.release = job->want;
				job.reset();
				return true;
			}

			int percent() const override { return job ? job->percent.load() : 0; }

			void cancel() override
			{
				if (looking) looker->cancel();
				looking = false;
				if (!job) return;
				std::unique_lock<std::mutex> l(job->finishing);
				job->stop = true;
				bool ready = job->done;
				l.unlock();
				if (ready) { std::error_code e; std::filesystem::remove_all(folder + "/.update", e); }	// 다 받았는데 아직 알리지 않았다
				job.reset();
			}

		private:
			std::string caFile, folder, api, files;
			bool test = false, looking = false;
			std::unique_ptr<IFetcher> looker;
			std::shared_ptr<Release> found;
			std::shared_ptr<Job> job;
		};

		// 화면을 시험할 때: 새 버전이 늘 있고, 3초 동안 받는다
		class MockUpdater : public IUpdater
		{
		public:
			std::string installed() const override { return BA_VERSION; }
			bool usable() const override { return true; }
			std::string waiting() const override { return ""; }
			void look() override { at = av_gettime_relative(); fetching = false; }
			void fetch(const Release&) override { at = av_gettime_relative(); fetching = true; }
			int percent() const override { return at && fetching ? (int)std::min<int64_t>(100, (av_gettime_relative() - at) / 30000) : 0; }
			void cancel() override { at = 0; }
			bool poll(Result& r) override
			{
				if (!at || av_gettime_relative() - at < (fetching ? 3000000 : 1000000)) return false;
				at = 0;
				r = Result();
				r.release.version = "9.9.9";
				r.release.size = 20300000;
				return true;
			}

		private:
			int64_t at = 0;
			bool fetching = false;
		};
	}

	std::unique_ptr<IUpdater> makeUpdater(const std::string& ca) { return std::unique_ptr<IUpdater>(new Updater(ca)); }
	std::unique_ptr<IUpdater> makeMockUpdater() { return std::unique_ptr<IUpdater>(new MockUpdater); }
}
