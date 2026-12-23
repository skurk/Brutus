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
	inline constexpr int sampleRate = 12000;
	inline constexpr int codedBits = 126;
	inline constexpr int shortCodedBits = 82;
	inline constexpr int preambleLength = 20;
	inline constexpr int pilotCount = 10;
	inline constexpr int symbols = preambleLength + pilotCount + codedBits;
	inline constexpr int shortSymbols = preambleLength + pilotCount + shortCodedBits;
	inline constexpr double rollOff = 0.35;
	inline constexpr std::array speeds{Speed::fast, Speed::normal, Speed::dx, Speed::deep};
	inline constexpr int symbolSamples(Speed speed) { return 160 << static_cast<int>(speed); }
	inline constexpr int frameSamples(Speed speed, bool compact = false) { return (compact ? shortSymbols : symbols) * symbolSamples(speed); }
	inline constexpr double frameSeconds(Speed speed, bool compact = false) { return double(frameSamples(speed, compact)) / sampleRate; }
	inline constexpr int pilotIndex(int p) { return preambleLength + (p + 1) * codedBits / pilotCount + p; }
	inline constexpr std::array<int, preambleLength> preamble{1,-1,1,1,1,-1,-1,1,-1,1,-1,-1,-1,1,1,1,1,-1,1,-1};
	inline constexpr std::array<int, pilotCount> pilots{1,1,-1,1,-1,-1,1,1,-1,-1};
	
	std::string_view speedName(Speed speed);
	std::string_view kindName(FrameType kind);
	bool validCallsign(std::string_view call);
	std::uint64_t encodeCallsign(std::string_view call);
	std::string decodeCallsign(std::uint64_t value);
	std::uint64_t encodePacket(Packet packet);
	std::optional<Packet> decodePacket(std::uint64_t word);
	std::array<int, codedBits> encodeCodeword(Packet packet, FecScheme scheme = FecScheme::polar);
	std::array<int, shortCodedBits> encodeShortCodeword(Packet packet);
	std::optional<Packet> decodeCodeword(std::span<const double, codedBits> input, FecScheme scheme = FecScheme::polar);
	std::optional<Packet> decodeShortCodeword(std::span<const double, shortCodedBits> input);
	std::optional<Packet> decodeAnyCodeword(std::span<const double, codedBits> input);
	std::vector<float> modulate(Packet packet, Speed speed, double centerHz, double phase = 0, double amplitude = 0.3, FecScheme scheme = FecScheme::polar, bool compact = false);

}
