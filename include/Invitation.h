#pragma once

#include "Speed.h"

namespace Brutus
{
	struct Invitation
	{
		std::string name;
		std::uint16_t id;
		int hz, snr, batch;
		Speed speed;
		double heardAt;
		int bandwidth{2400};
		std::string locator{};
	};
}

