#include "visualizer.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <dirent.h>
#include <projectM-4/projectM.h>
#include <random>

namespace ba
{
	using Clock = std::chrono::steady_clock;

	Visualizer::Visualizer(SDL_Renderer* top, std::shared_ptr<Speaker> sp, const std::string& dir) : top(top), speaker(std::move(sp))
	{
		if (DIR* d = opendir(dir.c_str()))
		{
			while (dirent* e = readdir(d))
			{
				size_t n = strlen(e->d_name);
				if (e->d_name[0] != '.' && n > 5 && !strcmp(e->d_name + n - 5, ".milk")) files.push_back(dir + "/" + e->d_name);
			}
			closedir(d);
		}
		SDL_RendererInfo info;
		if (files.empty() || SDL_GetRendererInfo(top, &info) || strcmp(info.name, "opengles2")) { SDL_Log("visualizer: off, %d presets", (int)files.size()); broken = true; return; }
		std::shuffle(files.begin(), files.end(), std::mt19937(std::random_device{}()));
	}

	bool Visualizer::start()
	{
		for (int i = 0; i < Buffers; i++)
		{
			tex[i] = SDL_CreateTexture(top, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, W, H);
			if (!tex[i] || SDL_GL_BindTexture(tex[i], nullptr, nullptr)) { SDL_Log("visualizer: %s", SDL_GetError()); return false; }
			GLint t = 0;
			glGetIntegerv(GL_TEXTURE_BINDING_2D, &t);
			id[i] = t;
			SDL_GL_UnbindTexture(tex[i]);
			SDL_SetTextureScaleMode(tex[i], SDL_ScaleModeLinear);
			SDL_SetTextureBlendMode(tex[i], SDL_BLENDMODE_NONE);
		}
		glFinish();

		// SDL's context is current after the calls above. The worker gets one of the same kind that shares its textures
		EGLDisplay dpy = eglGetCurrentDisplay();
		EGLContext own = eglGetCurrentContext();
		EGLint cfgId = 0, n = 0;
		EGLConfig cfg = nullptr;
		if (dpy == EGL_NO_DISPLAY || own == EGL_NO_CONTEXT || !eglQueryContext(dpy, own, EGL_CONFIG_ID, &cfgId)) { SDL_Log("visualizer: no EGL context"); return false; }
		const EGLint byId[] = {EGL_CONFIG_ID, cfgId, EGL_NONE}, version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
		if (!eglChooseConfig(dpy, byId, &cfg, 1, &n) || n < 1) { SDL_Log("visualizer: no EGL config"); return false; }
		EGLContext mine = eglCreateContext(dpy, cfg, own, version);
		if (mine == EGL_NO_CONTEXT) { SDL_Log("visualizer: no OpenGL ES 3 context (%x)", eglGetError()); return false; }
		display = dpy;
		context = mine;
		SDL_Log("visualizer: %d presets", (int)files.size());
		thread = std::thread([this] { work(); });
		return true;
	}

	Visualizer::~Visualizer()
	{
		release();
	}

	void Visualizer::release()
	{
		if (!thread.joinable() && !tex[0]) return;
		{ std::lock_guard<std::mutex> l(m); quit = true; }
		cv.notify_all();
		if (thread.joinable()) thread.join();
		if (on) speaker->listen(false);
		if (context) eglDestroyContext(display, context);
		context = display = nullptr;
		for (SDL_Texture*& t : tex) if (t) { SDL_DestroyTexture(t); t = nullptr; }
		ready = shown = -1;
		on = quit = isNew = false;
		skip = false;
		SDL_Log("visualizer: released");
	}

	void Visualizer::presented()
	{
		// A swap submits the top panel's reads but need not finish them. The worker
		// may reuse the old shown texture as soon as picture() selects another one.
		glFinish();
	}

	void Visualizer::run(bool want, bool full)
	{
		if (!ok()) return;
		if (!thread.joinable() && (!want || !start()))
		{
			if (want) { broken = true; release(); }
			return;
		}
		std::lock_guard<std::mutex> l(m);
		whole = full;
		if (on == want) return;
		on = want;
		speaker->listen(want);
		cv.notify_all();
	}

	bool Visualizer::fresh()
	{
		std::lock_guard<std::mutex> l(m);
		bool r = isNew && on;
		isNew = false;
		return r;
	}

	SDL_Texture* Visualizer::picture(SDL_Rect& part)
	{
		std::lock_guard<std::mutex> l(m);
		if (ready >= 0) { shown = ready; ready = -1; }
		if (shown < 0) return nullptr;
		part = size[shown];
		return tex[shown];
	}

	void Visualizer::work()
	{
		if (!eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context)) { SDL_Log("visualizer: context (%x)", eglGetError()); broken = true; return; }
		projectm_handle pm = nullptr;
		GLuint fbo[Buffers] = {};
		std::vector<int16_t> pcm;
		size_t at = 0, failures = 0;
		bool failed = false;
		int frames = 0, slow = 0, w = 0, h = 0;
		Clock::time_point since{}, due{};

		auto load = [&](bool smooth) {
			failed = false;
			projectm_load_preset_file(pm, files[at].c_str(), smooth);
			failures = failed ? failures + 1 : 0;
			at = (at + 1) % files.size();
			frames = slow = 0;
			since = Clock::now();
		};

		for (;;)
		{
			{
				std::unique_lock<std::mutex> l(m);
				if (!on && !quit)
				{
					cv.wait(l, [&] { return on || quit; });
					due = Clock::now();
				}
				if (quit) break;
			}
			if (!pm)
			{
				glGenFramebuffers(Buffers, fbo);
				bool complete = true;
				for (int i = 0; i < Buffers; i++)
				{
					glBindFramebuffer(GL_FRAMEBUFFER, fbo[i]);
					glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, id[i], 0);
					if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) complete = false;
				}
				pm = complete ? projectm_create() : nullptr;
				if (!pm) { SDL_Log("visualizer: projectM could not start"); broken = true; break; }
				projectm_set_mesh_size(pm, 32, 24);
				projectm_set_fps(pm, Fps);
				projectm_set_soft_cut_duration(pm, 1.5);
				projectm_set_preset_locked(pm, true);		// this thread decides when to change
				projectm_set_preset_switch_failed_event_callback(pm, [](const char*, const char*, void* f) { *(bool*)f = true; }, &failed);
				projectm_set_window_size(pm, w = WideW, h = WideH);
				load(false);
			}

			auto start = Clock::now();
			if (skip.exchange(false) || failed || slow > Fps) load(false);
			else if (start - since > std::chrono::seconds(PresetSeconds)) load(true);
			if (failures >= files.size()) { SDL_Log("visualizer: no usable presets"); broken = true; break; }
			if (failed) continue;

			speaker->heard(pcm);
			if (!pcm.empty()) projectm_pcm_add_int16(pm, pcm.data(), pcm.size() / 2, PROJECTM_STEREO);

			int b = 0;
			{
				std::lock_guard<std::mutex> l(m);
				while (b == ready || b == shown) b++;
				size[b] = whole ? SDL_Rect{0, 0, FullW, FullH} : SDL_Rect{0, 0, WideW, WideH};
			}
			if (size[b].w != w || size[b].h != h)
			{
				projectm_set_window_size(pm, w = size[b].w, h = size[b].h);
				frames = 0;				// the first frame in a new size takes longer
			}
			projectm_opengl_render_frame_fbo(pm, fbo[b]);
			glFinish();						// the main thread may draw it as soon as it is handed over
			{
				std::lock_guard<std::mutex> l(m);
				ready = b;
				isNew = true;
			}

			// Presets that this GPU can't draw in time are left again. The first frames include compiling the shaders
			auto now = Clock::now();
			if (++frames > 10 && now - start > std::chrono::milliseconds(45)) slow++;
			due = std::max(due + std::chrono::microseconds(1000000 / Fps), now);
			std::unique_lock<std::mutex> l(m);
			cv.wait_until(l, due, [&] { return quit; });
		}
		if (pm) projectm_destroy(pm);
		glDeleteFramebuffers(Buffers, fbo);
		eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
	}
}
