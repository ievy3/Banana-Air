// Finds AirPlay speakers by mDNS and points the radio at the chosen one.
#pragma once
#include "core/receiver.h"
#include "speaker.h"
#include <memory>

namespace ba
{
	std::unique_ptr<IOutputs> makeOutputs(std::shared_ptr<Speaker> speaker, const std::string& sender);
	std::unique_ptr<IOutputs> makeMockOutputs();
	class MdnsBrowser		// asks from its own thread. BananaOS has no mDNS service to ask instead
	{
	public:
		MdnsBrowser();
		~MdnsBrowser();
		void look(bool on);
		bool poll(std::vector<Receiver>& r);
	private:
		struct Impl;
		std::unique_ptr<Impl> d;
	};
}
