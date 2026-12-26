#pragma once

#include <utility>
#include "ModemSettings.h"

// builds a compile-time lookup table for data bits in a radio frame.
// It skips the preamble and pilot symbols, recording each data symbol's position
// and how many pilots precede it.
// The receiver uses those positions to extract bits and compensate for channel changes
// between pilots. The tables cover legacy full and z=22 layouts; variable frames use runtime positions.

namespace Brutus::detail
{
	template<int DataBits> inline constexpr auto DataBitsInFrameLookup()
	{
		std::array<std::pair<int,int>, DataBits> data{};
		int bit = 0;
		int pilot = 0;

		for (int k = preambleLength; k < preambleLength + pilotCount + DataBits; ++k)
		{
			if (pilot < pilotCount && k == preambleLength + (pilot + 1) * DataBits / pilotCount + pilot)
			{
				++pilot;
			}
			else
			{
				data[bit++] = {k, pilot};
			}
		}
		return data;
	}

	inline constexpr auto dataPositions = DataBitsInFrameLookup<codedBits>();
	inline constexpr auto shortDataPositions = DataBitsInFrameLookup<shortCodedBits>();
	std::vector<double> pulse(int samplesPerSymbol);
}
