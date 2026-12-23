// FFmpeg로 방송을 받아 SDL 오디오로 소리를 내고, 때가 된 그림을 화면에 넘긴다.
//
// 연결마다 Session이 하나 있고 스레드 셋(받기, 소리 풀기, 그림 풀기)을 쓴다. 채널을 바꾸면 새 Session으로 바로
// 갈아 끼우고, 이전 것은 abort를 보고 혼자 끝난다. 이름 풀이처럼 중간에 끊을 수 없는 일에 걸려 있어도 새 방송과
// 화면은 기다리지 않는다. 소리는 current만 내므로 이전 방송은 갈아 끼우는 순간 조용해진다.
#include "player.h"
#include "core/stream.h"
#include "core/text.h"
#include <SDL.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <list>
#include <mutex>
#include <thread>
#include <unistd.h>
extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/opt.h>
#include <libavutil/time.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace ba
{
	namespace
	{
		constexpr int Rate = 48000, DeviceSamples = 1024;
		constexpr double RingSeconds = 1.5;			// 풀어 둔 소리
		constexpr size_t SoftBytes = 12 << 20, HardBytes = 48 << 20;
		constexpr int MaxFrames = 6;
		const char* Protocols = "http,https,tcp,tls,crypto";

		int64_t nowMs() { return av_gettime_relative() / 1000; }

		struct Session
		{
			uint64_t req = 0;
			Channel ch;
			std::string caFile;
			int maxHeight = 720;
			bool canSound = false;
			std::atomic<bool> abort{false}, ioAbort{false}, done{false};
			std::thread thread;

			// 받는 스레드만 쓴다
			bool tlsBad = false, blocked = false;
			int refused = 0;
			Err fatal = Err::None;
			int (*defaultOpen)(AVFormatContext*, AVIOContext**, const char*, int, AVDictionary**) = nullptr;

			std::mutex m;
			std::condition_variable cv;
			std::deque<AVPacket*> aq, vq;
			size_t bytes = 0;
			bool haveA = false, haveV = false, demuxEnd = false, aEnd = false, vEnd = false;
			std::deque<PlayerEvent> events;

			// 소리: 원형 버퍼. ringEnd는 마지막 표본의 방송 시각
			std::vector<int16_t> ring;
			size_t head = 0, count = 0;		// 스테레오 표본 단위
			double ringEnd = 0;
			bool running = false, sounded = false;
			double cbPts = 0;
			int64_t cbAt = 0, lastProgress = 0;

			struct Frame { AVFrame* f; double pts; };
			std::deque<Frame> frames;
			bool shown = false;
			double basePts = 0;				// 소리가 없는 방송의 시계
			int64_t baseAt = 0, lastShown = 0;

			~Session()
			{
				for (auto* p : aq) av_packet_free(&p);
				for (auto* p : vq) av_packet_free(&p);
				for (auto& f : frames) av_frame_free(&f.f);
			}

			size_t cap() const { return ring.size() / 2; }

			// m을 잡고 부른다
			void emit(PlayerEvent::Type t, Err e = Err::None, const std::string& s = "")
			{
				if (!abort) events.push_back({t, req, e, s});
			}
			void progress(int64_t now)
			{
				if (now - lastProgress < 250) return;
				lastProgress = now;
				emit(PlayerEvent::Progress);
			}
			double clock(int64_t now) const
			{
				if (haveA && canSound)
				{
					if (!sounded) return basePts;
					double run = running ? std::min(0.1, (now - cbAt) / 1000.0) : 0;
					return cbPts + run - (double)DeviceSamples / Rate;
				}
				return basePts + (now - baseAt) / 1000.0;
			}
		};
		typedef std::shared_ptr<Session> SessionPtr;

		thread_local Session* logSession = nullptr;

		// FFmpeg의 기록에는 방송 주소가 들어 있어서 남기지 않는다. 인증서 문제인지만 알아낸다
		void onLog(void* ctx, int level, const char* fmt, va_list args)
		{
			if (level <= AV_LOG_ERROR && logSession && strstr(fmt, "certificate")) logSession->tlsBad = true;
			static const bool debug = getenv("BA_FFMPEG_LOG") != nullptr;	// 개발할 때만
			if (debug) av_log_default_callback(ctx, level, fmt, args);
		}

		int interrupted(void* p)
		{
			Session* s = (Session*)p;
			return s->abort || s->ioAbort;
		}

		Err classify(int e, const Session& s)
		{
			if (s.fatal != Err::None) return s.fatal;
			if (s.blocked) return Err::BadAddress;
			if (s.tlsBad) return Err::Tls;
			switch (e)
			{
			case AVERROR_HTTP_UNAUTHORIZED: case AVERROR_HTTP_FORBIDDEN: case AVERROR_HTTP_OTHER_4XX: return Err::Denied;
			case AVERROR_HTTP_NOT_FOUND: case AVERROR_HTTP_BAD_REQUEST: return Err::NotFound;
			case AVERROR_INVALIDDATA: case AVERROR_DEMUXER_NOT_FOUND: case AVERROR_DECODER_NOT_FOUND: case AVERROR_STREAM_NOT_FOUND:
			case AVERROR_PATCHWELCOME: case AVERROR_PROTOCOL_NOT_FOUND: case AVERROR(ENOSYS): return Err::Unsupported;
			case AVERROR(EINVAL): case AVERROR(EPERM): return Err::BadAddress;
			case AVERROR_EOF: return Err::Ended;
			case AVERROR(ETIMEDOUT): return Err::Timeout;
			default: return Err::Network;
			}
		}

		bool allowedUrl(const char* url)
		{
			std::string u = lower(std::string(url).substr(0, 16));
			if (startsWith(u, "crypto+") || startsWith(u, "crypto:")) u = u.substr(7);
			return startsWith(u, "http://") || startsWith(u, "https://");
		}

		void netOptions(const Session& s, AVDictionary** o)
		{
			av_dict_set(o, "tls_verify", "1", 0);
			if (!s.caFile.empty()) av_dict_set(o, "ca_file", s.caFile.c_str(), 0);
			// 화면이 정한 제한(첫 출력 12초, 멈춤 10초)이 먼저다. 이것은 버려진 연결이 남지 않게 하는 안전장치다
			av_dict_set(o, "rw_timeout", "15000000", 0);
			av_dict_set(o, "user_agent", "BananaAir/0.3", AV_DICT_DONT_OVERWRITE);
		}

		// HLS의 하위 재생목록, 조각, 키를 여는 곳. 첫 연결과 같은 제한과 인증서 검증을 건다
		int openNested(AVFormatContext* c, AVIOContext** pb, const char* url, int flags, AVDictionary** opts)
		{
			Session* s = (Session*)c->opaque;
			if (!allowedUrl(url)) { s->fatal = Err::BadAddress; s->ioAbort = true; return AVERROR(EPERM); }
			s->tlsBad = false;
			AVDictionary* o = nullptr;
			if (opts) av_dict_copy(&o, *opts, 0);
			netOptions(*s, &o);
			int r = s->defaultOpen(c, pb, url, flags, &o);
			if (opts) { av_dict_free(opts); *opts = o; }
			else av_dict_free(&o);
			if (r < 0 && s->tlsBad) { s->fatal = Err::Tls; s->ioAbort = true; }
			// 목록은 열리는데 조각이 계속 거부되면 기다려도 나아지지 않는다
			bool refused = r == AVERROR_HTTP_FORBIDDEN || r == AVERROR_HTTP_UNAUTHORIZED || r == AVERROR_HTTP_NOT_FOUND;
			s->refused = refused ? s->refused + 1 : r >= 0 ? 0 : s->refused;
			if (s->refused >= 4) { s->fatal = classify(r, *s); s->ioAbort = true; }
			return r;
		}

		std::string option(void* obj, const char* name)
		{
			uint8_t* v = nullptr;
			std::string s;
			if (av_opt_get(obj, name, AV_OPT_SEARCH_CHILDREN, &v) >= 0 && v) s = (const char*)v;
			av_free(v);
			return s;
		}

		// 주소를 열어 재생목록이면 따라가고, 방송이면 연결을 그대로 쓴다
		int openInput(Session& s, AVFormatContext** out, AVIOContext** ownPb)
		{
			std::string url = s.ch.url;
			size_t colon = url.find("://");
			if (colon != std::string::npos) url = lower(url.substr(0, colon)) + url.substr(colon);	// FFmpeg는 HTTPS://를 모른다
			for (int hop = 0; hop < 4; hop++)
			{
				if (!allowedUrl(url.c_str())) { s.blocked = true; return AVERROR(EPERM); }
				AVDictionary* o = nullptr;
				netOptions(s, &o);
				av_dict_set(&o, "protocol_whitelist", Protocols, 0);
				AVIOInterruptCB cb{interrupted, &s};
				AVIOContext* pb = nullptr;
				int r = avio_open2(&pb, url.c_str(), AVIO_FLAG_READ, &cb, &o);
				av_dict_free(&o);
				if (r < 0) return r;
				std::string final = option(pb, "location");
				if (!final.empty()) url = final;

				unsigned char head[16];
				int n = avio_read(pb, head, sizeof head);
				if (n <= 0) { r = n < 0 ? n : AVERROR_EOF; avio_closep(&pb); return r; }
				std::string text((char*)head, n);
				bool list = looksLikePlaylist(text);
				if (list)
				{
					char buf[4096];
					while (text.size() < (2 << 20) && (n = avio_read(pb, (unsigned char*)buf, sizeof buf)) > 0) text.append(buf, n);
					avio_closep(&pb);
					if (s.abort) return AVERROR_EXIT;
					SubPlaylist p = readSubPlaylist(text, url, s.maxHeight);
					if (p.type == SubPlaylist::Goto) { url = p.url; continue; }
					if (p.type == SubPlaylist::Empty || p.type == SubPlaylist::Locked) return AVERROR_INVALIDDATA;
					if (p.type == SubPlaylist::Blocked) return AVERROR(EPERM);
				}

				AVFormatContext* c = avformat_alloc_context();
				if (!c) { avio_closep(&pb); return AVERROR(ENOMEM); }
				c->interrupt_callback = cb;
				c->opaque = &s;
				s.defaultOpen = c->io_open;
				c->io_open = openNested;
				bool tv = s.ch.kind == Kind::TV;
				c->probesize = tv ? 2 << 20 : 256 << 10;
				c->max_analyze_duration = (tv ? 3 : 2) * AV_TIME_BASE;
				o = nullptr;
				av_dict_set(&o, "protocol_whitelist", Protocols, 0);
				if (list)
				{
					// 확장자가 특이한 조각도 받는다. 여는 곳은 위의 openNested가 http, https로 막고 있다
					av_dict_set(&o, "allowed_extensions", "ALL", 0);
					av_dict_set(&o, "extension_picky", "0", 0);
				}
				else
				{
					avio_seek(pb, 0, SEEK_SET);	// 읽은 16바이트는 아직 버퍼에 있다
					c->pb = pb;
					*ownPb = pb;
				}
				r = avformat_open_input(&c, url.c_str(), nullptr, &o);
				av_dict_free(&o);
				if (r < 0) return r;
				*out = c;
				return avformat_find_stream_info(c, nullptr);
			}
			return AVERROR_INVALIDDATA;
		}

		AVCodecContext* openDecoder(AVFormatContext* c, int stream, const AVCodec* dec)
		{
			AVCodecContext* a = avcodec_alloc_context3(dec);
			if (!a) return nullptr;
			avcodec_parameters_to_context(a, c->streams[stream]->codecpar);
			a->pkt_timebase = c->streams[stream]->time_base;
			if (dec->type == AVMEDIA_TYPE_VIDEO) a->thread_count = std::max(1, std::min(4, (int)std::thread::hardware_concurrency()));
			if (avcodec_open2(a, dec, nullptr) < 0) avcodec_free_context(&a);
			return a;
		}

		AVPacket* nextPacket(Session& s, std::deque<AVPacket*>& q)
		{
			std::unique_lock<std::mutex> l(s.m);
			s.cv.wait(l, [&] { return s.abort || !q.empty() || s.demuxEnd; });
			if (s.abort || q.empty()) return nullptr;
			AVPacket* p = q.front();
			q.pop_front();
			s.bytes -= p->size;
			s.cv.notify_all();
			return p;
		}

		void decodeAudio(SessionPtr sp, AVCodecContext* dec, AVRational tb)
		{
			Session& s = *sp;
			SwrContext* swr = nullptr;
			AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO, inLayout = {};
			int inRate = 0, inFmt = -1;
			AVFrame* f = av_frame_alloc();
			std::vector<int16_t> out;
			for (bool flushing = false; !s.abort;)
			{
				AVPacket* p = flushing ? nullptr : nextPacket(s, s.aq);
				if (!p) flushing = true;
				int r = avcodec_send_packet(dec, p);
				av_packet_free(&p);
				if (r < 0 && r != AVERROR(EAGAIN) && r != AVERROR_EOF) continue;	// 깨진 조각 하나는 건너뛴다
				while (!s.abort && (r = avcodec_receive_frame(dec, f)) >= 0)
				{
					if (!swr || f->sample_rate != inRate || f->format != inFmt || av_channel_layout_compare(&inLayout, &f->ch_layout))
					{
						swr_free(&swr);
						if (swr_alloc_set_opts2(&swr, &stereo, AV_SAMPLE_FMT_S16, Rate, &f->ch_layout, (AVSampleFormat)f->format, f->sample_rate, 0, nullptr) < 0 || swr_init(swr) < 0)
						{
							swr_free(&swr);
							av_frame_unref(f);
							continue;
						}
						inRate = f->sample_rate;
						inFmt = f->format;
						av_channel_layout_uninit(&inLayout);
						av_channel_layout_copy(&inLayout, &f->ch_layout);
					}
					int max = swr_get_out_samples(swr, f->nb_samples);
					out.resize(std::max(0, max) * 2);
					uint8_t* dst = (uint8_t*)out.data();
					int n = swr_convert(swr, &dst, max, (const uint8_t**)f->extended_data, f->nb_samples);
					double pts = f->best_effort_timestamp == AV_NOPTS_VALUE ? NAN : f->best_effort_timestamp * av_q2d(tb);
					av_frame_unref(f);
					if (n <= 0) continue;
					std::unique_lock<std::mutex> l(s.m);
					s.cv.wait(l, [&] { return s.abort || s.count < RingSeconds * Rate; });
					if (s.abort) break;
					if (s.ring.empty()) s.ring.resize(Rate * 2 * 4);
					n = std::min(n, (int)(s.cap() - s.count));
					for (int i = 0; i < n; i++)
					{
						size_t at = (s.head + s.count + i) % s.cap();
						s.ring[at * 2] = out[i * 2];
						s.ring[at * 2 + 1] = out[i * 2 + 1];
					}
					s.count += n;
					s.ringEnd = (std::isnan(pts) ? s.ringEnd : pts) + (double)n / Rate;
				}
				if (flushing) break;
			}
			av_frame_free(&f);
			swr_free(&swr);
			av_channel_layout_uninit(&inLayout);
			avcodec_free_context(&dec);
			std::lock_guard<std::mutex> l(s.m);
			s.aEnd = true;
			s.cv.notify_all();
		}

		void decodeVideo(SessionPtr sp, AVCodecContext* dec, AVRational tb)
		{
			Session& s = *sp;
			SwsContext* sws = nullptr;
			AVFrame* f = av_frame_alloc();
			double lastPts = 0;
			for (bool flushing = false; !s.abort;)
			{
				AVPacket* p = flushing ? nullptr : nextPacket(s, s.vq);
				if (!p) flushing = true;
				int r = avcodec_send_packet(dec, p);
				av_packet_free(&p);
				if (r < 0 && r != AVERROR(EAGAIN) && r != AVERROR_EOF) continue;
				while (!s.abort && avcodec_receive_frame(dec, f) >= 0)
				{
					double pts = f->best_effort_timestamp == AV_NOPTS_VALUE ? lastPts + 0.033 : f->best_effort_timestamp * av_q2d(tb);
					lastPts = pts;
					AVFrame* o = av_frame_alloc();
					if (f->format == AV_PIX_FMT_YUV420P || f->format == AV_PIX_FMT_YUVJ420P)
					{
						if (f->format == AV_PIX_FMT_YUVJ420P) f->color_range = AVCOL_RANGE_JPEG;
						av_frame_move_ref(o, f);
					}
					else
					{
						sws = sws_getCachedContext(sws, f->width, f->height, (AVPixelFormat)f->format, f->width, f->height, AV_PIX_FMT_YUV420P, SWS_BILINEAR, nullptr, nullptr, nullptr);
						o->width = f->width; o->height = f->height; o->format = AV_PIX_FMT_YUV420P;
						if (!sws || av_frame_get_buffer(o, 0) < 0) { av_frame_free(&o); av_frame_unref(f); continue; }
						av_frame_copy_props(o, f);
						sws_scale(sws, f->data, f->linesize, 0, f->height, o->data, o->linesize);
						av_frame_unref(f);
					}
					std::unique_lock<std::mutex> l(s.m);
					s.cv.wait(l, [&] { return s.abort || s.frames.size() < MaxFrames; });
					if (s.abort) { av_frame_free(&o); break; }
					// 소리보다 뒤처지면 참조되지 않는 그림을 건너뛰어 따라잡는다
					double lag = s.shown ? s.clock(nowMs()) - pts : 0;
					if (lag > 0.25 && lag < 10) dec->skip_frame = AVDISCARD_NONREF;
					else if (lag < 0.05) dec->skip_frame = AVDISCARD_DEFAULT;
					s.frames.push_back({o, pts});
				}
				if (flushing) break;
			}
			av_frame_free(&f);
			sws_freeContext(sws);
			avcodec_free_context(&dec);
			std::lock_guard<std::mutex> l(s.m);
			s.vEnd = true;
			s.cv.notify_all();
		}

		void runSession(SessionPtr sp)
		{
			Session& s = *sp;
			logSession = &s;
			AVFormatContext* c = nullptr;
			AVIOContext* ownPb = nullptr;
			std::thread ta, tv;
			int r = openInput(s, &c, &ownPb);
			int vi = -1, ai = -1;
			AVCodecContext *vd = nullptr, *ad = nullptr;
			bool wantTv = s.ch.kind == Kind::TV;
			if (r >= 0)
			{
				const AVCodec *vc = nullptr, *ac = nullptr;
				if (wantTv)
				{
					vi = av_find_best_stream(c, AVMEDIA_TYPE_VIDEO, -1, -1, &vc, 0);
					if (vi >= 0) vd = openDecoder(c, vi, vc);
				}
				ai = av_find_best_stream(c, AVMEDIA_TYPE_AUDIO, -1, vi, &ac, 0);
				if (ai >= 0) ad = openDecoder(c, ai, ac);
				if (wantTv ? !vd : !ad) r = AVERROR_DECODER_NOT_FOUND;
				else if (!wantTv && !s.canSound) { r = AVERROR(EIO); s.fatal = Err::Audio; }
			}
			if (r >= 0)
			{
				for (unsigned i = 0; i < c->nb_streams; i++)
					c->streams[i]->discard = ((int)i == vi && vd) || ((int)i == ai && ad) ? AVDISCARD_DEFAULT : AVDISCARD_ALL;
				{
					std::lock_guard<std::mutex> l(s.m);
					s.haveV = vd;
					s.haveA = ad && s.canSound;
				}
				if (vd) tv = std::thread(decodeVideo, sp, vd, c->streams[vi]->time_base);
				if (ad && s.canSound) ta = std::thread(decodeAudio, sp, ad, c->streams[ai]->time_base);
				else avcodec_free_context(&ad);

				Timeline line;
				std::string packetTitle;
				int64_t titleAt = 0;
				AVPacket* p = av_packet_alloc();
				while (!s.abort)
				{
					r = av_read_frame(c, p);
					if (r == AVERROR(EAGAIN)) { av_usleep(5000); continue; }
					if (r < 0) break;
					bool isA = p->stream_index == ai && s.haveA, isV = p->stream_index == vi && vd;
					if (!isA && !isV) { av_packet_unref(p); continue; }
					AVRational tb = c->streams[p->stream_index]->time_base;
					int64_t t = p->dts != AV_NOPTS_VALUE ? p->dts : p->pts;
					if (t != AV_NOPTS_VALUE)
					{
						double sec = t * av_q2d(tb);
						int64_t shift = llrint((line.fix(sec) - sec) / av_q2d(tb));
						if (p->pts != AV_NOPTS_VALUE) p->pts += shift;
						if (p->dts != AV_NOPTS_VALUE) p->dts += shift;
					}
					if (ownPb && nowMs() - titleAt > 500)
					{
						titleAt = nowMs();
						std::string raw = option(ownPb, "icy_metadata_packet");
						if (raw != packetTitle)
						{
							packetTitle = raw;
							std::lock_guard<std::mutex> l(s.m);
							s.emit(PlayerEvent::Title, Err::None, icyTitle(raw));
						}
					}
					AVPacket* own = av_packet_alloc();
					av_packet_move_ref(own, p);
					std::unique_lock<std::mutex> l(s.m);
					(isA ? s.aq : s.vq).push_back(own);
					s.bytes += own->size;
					s.cv.notify_all();
					// 한쪽이 비어 있는데 멈추면 서로 기다리게 되므로 그때는 더 받는다
					s.cv.wait(l, [&] {
						bool starving = (s.haveA && s.aq.empty()) || (s.haveV && s.vq.empty());
						size_t many = s.haveV ? 100000 : 600;	// 라디오는 십여 초까지만 쌓는다
						return s.abort || (s.bytes < SoftBytes && s.aq.size() < many) || (starving && s.bytes < HardBytes);
					});
				}
				av_packet_free(&p);
				{
					std::lock_guard<std::mutex> l(s.m);
					s.demuxEnd = true;
					s.cv.notify_all();
				}
				if (ta.joinable()) ta.join();
				if (tv.joinable()) tv.join();
				// 받아 둔 만큼은 끝까지 내보낸 뒤에 알린다
				std::unique_lock<std::mutex> l(s.m);
				for (int64_t until = nowMs() + 4000; !s.abort && nowMs() < until && ((s.haveA && s.count) || !s.frames.empty());)
					s.cv.wait_for(l, std::chrono::milliseconds(50));
			}
			else
			{
				avcodec_free_context(&vd);
				avcodec_free_context(&ad);
			}
			if (!s.abort)
			{
				std::lock_guard<std::mutex> l(s.m);
				s.emit(PlayerEvent::Error, classify(r, s));
			}
			avformat_close_input(&c);
			if (ownPb) avio_closep(&ownPb);
			logSession = nullptr;
			s.done = true;
		}

		class FfPlayer : public IScreenPlayer
		{
		public:
			FfPlayer(std::string ca, int maxH) : caFile(std::move(ca)), maxHeight(maxH)
			{
				av_log_set_callback(onLog);
				avformat_network_init();
			}

			~FfPlayer() override
			{
				close();
				// 끊을 수 없는 일에 걸린 연결은 기다리지 않는다. 이어서 프로세스가 끝난다
				for (int64_t until = nowMs() + 1500; !old.empty() && nowMs() < until; av_usleep(5000)) reap();
				for (auto& s : old) s->thread.detach();
				av_frame_free(&shownFrame);
			}

			void open(uint64_t req, const Channel& ch) override
			{
				drop();
				if (!device) openDevice();
				SessionPtr s = std::make_shared<Session>();
				s->req = req;
				s->ch = ch;
				s->caFile = caFile;
				s->maxHeight = maxHeight;
				s->canSound = device != 0;
				s->thread = std::thread(runSession, s);
				std::lock_guard<std::mutex> l(currentLock);
				current = s;
			}

			void close() override
			{
				drop();
				if (device) SDL_CloseAudioDevice(device);
				device = 0;
			}

			bool poll(PlayerEvent& e) override
			{
				reap();
				if (!current) return false;
				std::lock_guard<std::mutex> l(current->m);
				if (current->events.empty()) return false;
				e = current->events.front();
				current->events.pop_front();
				return true;
			}

			void setVolume(int v) override { gain = (float)v * v / 10000.f; }	// 귀에는 제곱이 고르게 들린다
			float level() const override { return loud; }
			const Picture* picture() const override { return shownFrame ? &pic : nullptr; }

			bool pump(int64_t, int& waitMs) override
			{
				waitMs = 100;
				if (!current) return false;
				Session& s = *current;
				int64_t now = nowMs();
				AVFrame* take = nullptr;
				{
					std::lock_guard<std::mutex> l(s.m);
					if (!s.haveV) return false;
					waitMs = 5;
					if (s.frames.empty())
					{
						// 소리 없는 방송이 끊겼다가 이어지면 시계를 새로 맞춘다
						if (!s.haveA && s.shown && now - s.lastShown > 500) s.baseAt = 0;
						return false;
					}
					if (!s.shown || (!s.haveA && !s.baseAt))
					{
						if (!s.shown) s.emit(PlayerEvent::FirstOutput);
						s.shown = true;
						s.basePts = s.frames.front().pts;
						s.baseAt = now;
						take = s.frames.front().f;
						s.frames.pop_front();
					}
					else
					{
						double clock = s.clock(now);
						while (!s.frames.empty())
						{
							double ahead = s.frames.front().pts - clock;
							// 소리와 그림의 시각이 크게 어긋난 방송은 그림을 제 속도로만 넘긴다
							bool due = ahead > 3 ? !take && now - s.lastShown >= 33 : ahead <= 0.004;
							if (!due) { waitMs = ahead > 3 ? 10 : std::max(1, std::min(20, (int)(ahead * 1000))); break; }
							av_frame_free(&take);
							take = s.frames.front().f;
							s.frames.pop_front();
						}
					}
					if (!take) return false;
					s.lastShown = now;
					s.progress(now);
					s.cv.notify_all();
				}
				av_frame_free(&shownFrame);
				shownFrame = take;
				for (int i = 0; i < 3; i++) { pic.plane[i] = take->data[i]; pic.pitch[i] = take->linesize[i]; }
				pic.w = take->width;
				pic.h = take->height;
				double sar = take->sample_aspect_ratio.num > 0 && take->sample_aspect_ratio.den > 0 ? av_q2d(take->sample_aspect_ratio) : 1;
				pic.aspect = pic.w * sar / std::max(1, pic.h);
				if (!(pic.aspect > 0.2 && pic.aspect < 5)) pic.aspect = (double)pic.w / std::max(1, pic.h);
				pic.fullRange = take->color_range == AVCOL_RANGE_JPEG;
				return true;
			}

		private:
			void drop()
			{
				SessionPtr s;
				{
					std::lock_guard<std::mutex> l(currentLock);
					s.swap(current);
				}
				loud = 0;
				av_frame_free(&shownFrame);
				if (!s) return;
				s->abort = true;
				{ std::lock_guard<std::mutex> l(s->m); s->cv.notify_all(); }
				old.push_back(s);
			}

			void reap()
			{
				for (auto it = old.begin(); it != old.end();)
					if ((*it)->done) { (*it)->thread.join(); it = old.erase(it); }
					else ++it;
			}

			void openDevice()
			{
				SDL_AudioSpec want{}, have{};
				want.freq = Rate;
				want.format = AUDIO_S16SYS;
				want.channels = 2;
				want.samples = DeviceSamples;
				want.callback = [](void* self, Uint8* out, int len) { ((FfPlayer*)self)->fill((int16_t*)out, len / 4); };
				want.userdata = this;
				device = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
				if (device) SDL_PauseAudioDevice(device, 0);
				else SDL_Log("audio: %s", SDL_GetError());
			}

			// SDL의 오디오 스레드
			void fill(int16_t* out, int n)
			{
				memset(out, 0, n * 4);
				SessionPtr sp;
				{
					std::lock_guard<std::mutex> l(currentLock);
					sp = current;
				}
				if (!sp) return;
				Session& s = *sp;
				std::lock_guard<std::mutex> l(s.m);
				if (s.abort || !s.haveA) return;
				int64_t now = nowMs();
				if (!s.running)
				{
					if (s.haveV && !s.shown) return;	// 첫 그림과 함께 시작한다
					double need = s.sounded ? 1.0 : 0.3;
					if (s.count < need * Rate && !s.aEnd) { loud = loud * 0.8f; return; }
					if (!s.count) return;
					s.running = true;
				}
				int k = std::min<size_t>(n, s.count);
				float g = gain, sum = 0;
				s.cbPts = s.ringEnd - (double)s.count / Rate;
				s.cbAt = now;
				for (int i = 0; i < k * 2; i++)
				{
					int16_t v = s.ring[(s.head * 2 + i) % s.ring.size()];
					sum += (float)v * v;
					out[i] = (int16_t)lrintf(v * g);
				}
				s.head = (s.head + k) % s.cap();
				s.count -= k;
				if (k < n) s.running = false;	// 모자라면 1초를 모은 뒤 잇는다
				if (k)
				{
					float rms = std::sqrt(sum / (k * 2)) / 32768.f;
					loud = std::max(loud * 0.85f, std::min(1.f, rms * 3));
					if (!s.sounded && !s.haveV) s.emit(PlayerEvent::FirstOutput);
					s.sounded = true;
					if (!s.haveV) s.progress(now);
				}
				s.cv.notify_all();
			}

			std::string caFile;
			int maxHeight;
			std::mutex currentLock;
			SessionPtr current;			// 바꾸는 것은 주 스레드뿐이다
			std::list<SessionPtr> old;
			SDL_AudioDeviceID device = 0;
			std::atomic<float> gain{0.36f}, loud{0};
			AVFrame* shownFrame = nullptr;
			Picture pic;
		};
	}

	std::unique_ptr<IScreenPlayer> makeFfPlayer(const std::string& ca, int maxHeight)
	{
		return std::unique_ptr<IScreenPlayer>(new FfPlayer(ca, maxHeight));
	}

	std::string findCaFile()
	{
		if (const char* e = getenv("BANANA_AIR_CA")) return e;
		for (const char* p : {"/etc/ssl/certs/ca-certificates.crt", "/etc/ssl/cert.pem", "/etc/pki/tls/certs/ca-bundle.crt"})
			if (access(p, R_OK) == 0) return p;
		return "";
	}
}
