#pragma once

#include "ModemSettings.h"

namespace Brutus
{
	struct Transmission
	{
		Packet packet;
		Speed speed;
		int hz;
		double start;
		double amplitude;
		bool compact{};
		FecScheme fec{FecScheme::polar};
		[[nodiscard]] double end() const { return start + frameSeconds(speed, compact); }
	};
}

