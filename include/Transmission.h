#pragma once

#include "ModemSettings.h"
#include "Speed.h"
#include "Packet.h"

namespace Brutus
{
	// The packet is the on-air form: a locator is already folded into its payload and zero-tail length.
	struct Transmission
	{
		Packet packet;
		Speed speed;
		int hz;
		double start;
		double amplitude;
		[[nodiscard]] double end() const { return start + frameSeconds(speed, packet.zeroPayloadBits); }
	};
}

