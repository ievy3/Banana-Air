// 채널 목록 받기. 이름 풀이처럼 끊을 수 없는 일이 있어 스레드를 기다리지 않고 떼어 놓는다. 쓰던 자료는 Job이 쥐고 있다.
#include "net.h"
#include "player.h"
#include <atomic>
#include <cstring>
#include <mutex>
#include <thread>
extern "C"
{
#include <libavformat/avformat.h>
#include <libavutil/time.h>
}

namespace ba
{
	namespace
	{
		constexpr int64_t TotalLimit = 120 * 1000000LL;		// 느린 연결로 큰 목록을 받을 만큼

		struct Job
		{
			std::string url, ca;
			size_t limit = 0;
			IFetcher::Work work;
			int64_t born = av_gettime_relative();
			std::atomic<bool> stop{false}, done{false};
			std::atomic<size_t> got{0};
			std::mutex working;			// cancel이 받은 뒤의 일이 끝나기를 기다린다
			IFetcher::Result result;	// done이 참이 된 뒤에만 읽는다
		};

		int interrupted(void* p)
		{
			Job* j = (Job*)p;
			return j->stop || av_gettime_relative() - j->born > TotalLimit;
		}

		int receive(Job& j, std::string& text)
		{
			std::string url = plainScheme(j.url);
			if (!allowedUrl(url.c_str())) return AVERROR(EPERM);
			AVDictionary* o = nullptr;
			netOptions(j.ca, Channel(), &o);
			av_dict_set(&o, "protocol_whitelist", Protocols, 0);
			AVIOInterruptCB cb{interrupted, &j};
			AVIOContext* pb = nullptr;
			int r = avio_open2(&pb, url.c_str(), AVIO_FLAG_READ, &cb, &o);
			av_dict_free(&o);
			if (r < 0) return r;
			int64_t size = avio_size(pb);
			j.result.tooBig = size > (int64_t)j.limit;
			char buf[32768];
			while (!j.result.tooBig && !j.result.binary && (r = avio_read_partial(pb, (unsigned char*)buf, sizeof buf)) > 0)
			{
				j.result.binary = memchr(buf, 0, r) != nullptr;
				j.result.tooBig = text.size() + r > j.limit;
				text.append(buf, r);
				j.got = text.size();
			}
			avio_closep(&pb);
			if (j.stop) return AVERROR_EXIT;
			if (j.result.tooBig || j.result.binary) return 0;
			if (r == AVERROR_EOF) r = 0;
			return r >= 0 && size > 0 && (int64_t)text.size() < size ? AVERROR(EIO) : r;	// 도중에 끊긴 목록을 다 받은 것으로 여기지 않는다
		}

		void run(std::shared_ptr<Job> j)
		{
			bool tls = false;
			std::string text;
			tlsTrouble = &tls;
			int r = receive(*j, text);
			tlsTrouble = nullptr;
			if (r < 0) j->result.err = tls ? Err::Tls : r == AVERROR_EXIT ? Err::Timeout : netError(r);
			std::lock_guard<std::mutex> l(j->working);
			if (j->stop) return;
			if (r >= 0 && !j->result.tooBig && !j->result.binary) j->work(text);
			j->done = true;
		}

		class Fetcher : public IFetcher
		{
		public:
			explicit Fetcher(std::string ca) : caFile(std::move(ca)) {}
			~Fetcher() override { cancel(); }

			void start(const std::string& url, size_t limit, Work work) override
			{
				cancel();
				job = std::make_shared<Job>();
				job->url = url;
				job->ca = caFile;
				job->limit = limit;
				job->work = std::move(work);
				std::thread(run, job).detach();
			}

			bool poll(Result& r) override
			{
				if (!job || !job->done) return false;
				r = job->result;
				job.reset();
				return true;
			}

			size_t received() const override { return job ? job->got.load() : 0; }

			void cancel() override
			{
				if (!job) return;
				job->stop = true;
				{ std::lock_guard<std::mutex> l(job->working); }
				job.reset();
			}

		private:
			std::string caFile;
			std::shared_ptr<Job> job;
		};

		class MockFetcher : public IFetcher
		{
		public:
			void start(const std::string& u, size_t, Work w) override { url = u; work = std::move(w); at = av_gettime_relative(); }
			size_t received() const override { return at ? (size_t)(av_gettime_relative() - at) : 0; }
			void cancel() override { at = 0; }

			bool poll(Result& r) override
			{
				if (!at || av_gettime_relative() - at < 1500000) return false;
				at = 0;
				if (url.find("offline") != std::string::npos) { r.err = Err::Network; return true; }
				if (url.find("radio-browser") != std::string::npos)
				{
					std::string text = "#EXTM3U\n";
					for (int i = 1; i <= 3; i++) text += "#RADIOBROWSERUUID:00000000-0000-4000-8000-00000000000" + std::to_string(i) + "\n#EXTINF:1,Sample Radio " + std::to_string(i) + "\nhttps://example.invalid/radio" + std::to_string(i) + "\n\n";
					work(text);
					return true;
				}
				static const char* const samples[][3] = {{"SampleNews", "kr", "News"}, {"SampleMusic", "kr", "Music;Culture"}, {"SampleKids", "jp", "Animation;Kids"}, {"SampleWorld", "us", "General"}, {"SampleSea", "fr", "Undefined"}};
				std::string text = "#EXTM3U\n";
				for (auto& s : samples) text += std::string("#EXTINF:-1 tvg-id=\"") + s[0] + "." + s[1] + "@SD\" group-title=\"" + s[2] + "\"," + s[0] + " (720p)\nhttps://example.invalid/" + s[0] + ".m3u8\n";
				work(text);
				return true;
			}

		private:
			std::string url;
			Work work;
			int64_t at = 0;
		};
	}

	std::unique_ptr<IFetcher> makeFetcher(const std::string& ca) { return std::unique_ptr<IFetcher>(new Fetcher(ca)); }
	std::unique_ptr<IFetcher> makeMockFetcher() { return std::unique_ptr<IFetcher>(new MockFetcher); }
}
