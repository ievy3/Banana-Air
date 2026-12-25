// Runs BananaOS's bluetooth script from a thread of its own: pairing can take a minute.
#pragma once
#include "core/bluetooth.h"
#include "speaker.h"
#include <memory>

namespace ba
{
	std::unique_ptr<IBluetooth> makeBluetooth(std::shared_ptr<Speaker> speaker);
	std::unique_ptr<IBluetooth> makeMockBluetooth();
}
