#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Receiver.h"
#include "Frame.h"
#include "FrameType.h"

namespace Brutus
{

	/*
	** Misc variables (might be shuffled around later)
    */

	inline constexpr int sampleRate = 12000;
	inline constexpr int payloadBits = 60;
	inline constexpr int codedBits = 156;
	inline constexpr int preambleLength = 20;
	inline constexpr int pilotCount = 10;
	inline constexpr int symbols = preambleLength + pilotCount + codedBits;
	inline constexpr int maxZeroPayloadBits = payloadBits;
	inline constexpr int locatorBits = 15;
	inline constexpr int reportZeroBits = payloadBits - 24;
	inline constexpr int pairZeroBits = payloadBits - 45;
	inline constexpr int ackZeroBits = payloadBits - 43;
	inline constexpr int callsignDescriptorZeroBits = payloadBits - 44;
	inline constexpr int extendedCallZeroBits = payloadBits - 41;

	std::string_view speedName(Speed speed);
	std::string_view kindName(FrameType kind);

	std::uint64_t encodeCallsign(std::string_view call);

	std::string decodeCallsign(std::uint64_t value);
	std::string decodeCallsign(std::uint64_t value, int characters);
	int base38LengthForBits(int bits);
	std::uint64_t base38Limit(int characters);

	std::vector<int> encodeVariableCodeword(Packet packet);
	std::vector<float> modulate(Packet packet, Speed speed, double centerHz, double phase = 0, double amplitude = 0.3);

	std::optional<Packet> decodeVariableCodeword(std::span<const double> input, int zeroPayloadBits);

	namespace detail
	{
		std::vector<double> pulse(int samplesPerSymbol);
	}

	inline constexpr double rollOff = 0.35;

	/*
	** Predefined arrays
    */

	inline constexpr std::array speeds
	{
		Speed::fast,
		Speed::normal,
		Speed::dx,
		Speed::deep
	};

	inline constexpr std::array<int, preambleLength> preamble
	{
		1, -1, 1, 1, 1, -1, -1, 1, -1, 1, -1, -1, -1, 1, 1, 1, 1, -1 ,1 ,-1
	};

	inline constexpr std::array<int, pilotCount> pilots
	{
		1, 1, -1, 1, -1, -1, 1, 1, -1, -1
	};

	/*
	** Support methods
    */

	bool validCallsign(std::string_view call);

	inline constexpr int transmittedBits(int zeroPayloadBits)
	{
		return codedBits - 2 * zeroPayloadBits;
	 }

	inline constexpr int dataSymbols(int zeroPayloadBits)
	{
		return preambleLength + pilotCount + transmittedBits(zeroPayloadBits);
	}

	inline constexpr int symbolSamples(Speed speed)
	{
		return 160 << static_cast<int>(speed);
	}

	inline constexpr int frameSamples(Speed speed, int zeroPayloadBits = 0)
	{
		return dataSymbols(zeroPayloadBits) * symbolSamples(speed);
	}

	inline constexpr double frameSeconds(Speed speed, int zeroPayloadBits = 0)
	{
		return double(frameSamples(speed, zeroPayloadBits)) / sampleRate;
	}

	inline constexpr int pilotIndex(int p)
	{
		return preambleLength + (p + 1) * codedBits / pilotCount + p;
	}
}

