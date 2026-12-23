#pragma once

#include "Bandwidth.h"
#include "Speed.h"

namespace Brutus
{
	class FindNextFrequency
	{
		public:
			FindNextFrequency() = delete;

			static int CQ(const BandEnergy& band, std::mt19937 &rng, int &previous, int width, Speed speed);
			static int SP(const BandEnergy &band, std::mt19937 &rng, int low, int high, Speed speed, std::span<const int> busy);
	};

}

