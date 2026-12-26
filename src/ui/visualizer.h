// MilkDrop visuals for the radio screen, drawn by projectM.
// It renders in its own thread with its own OpenGL ES 3 context, which shares textures with the top panel's SDL renderer.
// A slow preset or a shader that takes long to compile therefore never holds up the buttons or the sound.
#pragma once
#include "player/speaker.h"
#include <SDL.h>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ba
{
	class Visualizer
	{
	public:
		// Two shapes with about as many pixels: the wide picture of the radio screen, and the whole 4:3 panel
		static constexpr int WideW = 768, WideH = 384, FullW = 640, FullH = 480, W = WideW, H = FullH, Fps = 30, PresetSeconds = 25;

		Visualizer(SDL_Renderer* top, std::shared_ptr<Speaker> speaker, const std::string& presets);
		~Visualizer();
		Visualizer(const Visualizer&) = delete;
		Visualizer& operator=(const Visualizer&) = delete;

		bool ok() const { return !broken; }	// Context creation is deferred until radio playback.
		void run(bool on, bool full);
		void release();
		void presented();
		void next() { skip = true; }
		bool fresh();						// true once for each new picture
		SDL_Texture* picture(SDL_Rect& part);	// the newest picture, upside down, and the part of the texture it fills. Null before the first one. Valid until the next call

	private:
		static constexpr int Buffers = 3;
		bool start();
		void work();

		SDL_Renderer* top;
		std::shared_ptr<Speaker> speaker;
		std::vector<std::string> files;
		void *display = nullptr, *context = nullptr;
		SDL_Texture* tex[Buffers] = {};
		unsigned id[Buffers] = {};
		SDL_Rect size[Buffers] = {};

		std::mutex m;
		std::condition_variable cv;
		bool on = false, whole = false, quit = false, isNew = false;
		int ready = -1, shown = -1;			// ready: finished and not yet picked up
		std::atomic<bool> skip{false}, broken{false};
		std::thread thread;
	};
}
