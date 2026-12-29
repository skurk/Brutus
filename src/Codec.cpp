#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <set>
#include <stdexcept>

#include "ModemSettings.h"
#include "Frame.h"
#include "MessageType.h"
#include "LegacyRandom.h"

namespace Brutus
{
	constexpr int packetBits = 78;
		constexpr int infoBits = packetBits - 16;
		constexpr std::uint64_t payloadMask = (1ULL << payloadBits) - 1;
		constexpr std::string_view alphabet = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ/";
		constexpr std::array<int, 7> base38Bits{6,11,16,21,27,32,37};
		constexpr double pi = std::numbers::pi;

		int base38LengthForBits(int bits)
		{
			for (int n = 1; n <= 7; ++n)
			{
				if (base38Bits[n-1] == bits)
				{
					return n;
				}
			}
			return 0;
		}

		std::uint64_t base38Limit(int characters)
		{
			std::uint64_t value = 1;
			for (int i = 0; i < characters; ++i)
			{
				value *= 38;
			}
			return value;
		}

		const std::vector<std::vector<int>> &ldpcChecks()
		{
			static const auto checks = []
			{
				constexpr int checkCount = codedBits - packetBits;
				LegacyRandom random(2024 + packetBits);
				std::vector<std::vector<int>> rows(checkCount);
				for (int j = 0; j < checkCount; ++j)
				{
					rows[j].push_back(packetBits + j);
					if (j > 0) rows[j].push_back(packetBits + j - 1);
				}

				std::vector<int> degree(checkCount, 0);
				std::set<int> usedPairs;
				const auto pairKey = [](int a, int b)
				{
					return a * checkCount + b;
				};

				for (int column = 0; column < packetBits; ++column)
				{
					std::array<int, 3> chosen{};
					for (int attempt = 0;; ++attempt)
					{
						std::vector<int> keys(checkCount);
						for (auto &key : keys)
						{
							key = random.next();
						}
						std::vector<int> order(checkCount);
						std::iota(order.begin(), order.end(), 0);
						std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return keys[a] < keys[b]; });
						order.resize(6);
						std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return degree[a] < degree[b]; });
						order.resize(3);
						std::sort(order.begin(), order.end());
						std::copy_n(order.begin(), 3, chosen.begin());
						if (attempt == 299 ||
							(!usedPairs.contains(pairKey(chosen[0], chosen[1])) &&
							!usedPairs.contains(pairKey(chosen[0], chosen[2])) &&
							!usedPairs.contains(pairKey(chosen[1], chosen[2]))))
						{
							break;
						}
					}

					usedPairs.insert(pairKey(chosen[0], chosen[1]));
					usedPairs.insert(pairKey(chosen[0], chosen[2]));
					usedPairs.insert(pairKey(chosen[1], chosen[2]));

					for (int row : chosen)
					{
						rows[row].push_back(column);
						++degree[row];
					}
				}
				return rows;
			}();
			return checks;
		}

		/*
		** Compute CRC from polynominal 0x1021 over the type and payload bits
		*/
		std::uint16_t crc16(std::uint64_t info)
		{
			std::uint16_t crc = 0xffff;
			for (int bit = payloadBits + 1; bit >= 0; --bit)
			{
				const auto feedback = (crc >> 15) ^ ((info >> bit) & 1);
				crc = static_cast<std::uint16_t>((crc << 1) ^ (feedback != 0 ? 0x1021 : 0));
			}
			return crc;
		}

	/*
	** Convert speed to human readable name
	*/
	std::string_view speedName(Speed speed)
	{
		constexpr std::array<std::string_view, 4> names
		{
			"Fast",
			"Normal",
			"DX",
			"Deep"
		};
		return names.at(static_cast<std::size_t>(speed));
	}

	/*
	** Convert frame type to human readable name
	*/
	std::string_view kindName(FrameType kind)
	{
		constexpr std::array<std::string_view, 6> names
		{
			"CQ", "CALL", "RPT", "R_RPT", "FRAGMENT", "Unknown"
		};
		return names.at(static_cast<std::size_t>(kind));
	}

	/*
	** Validate callsigns from one through nineteen characters
	*/
	bool validCallsign(std::string_view call)
	{
		return !call.empty() && call.size() <= 19 && std::all_of(call.begin(), call.end(), [](char c)
		{
			const auto i = alphabet.find(c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c);
			return i != 0 && i != std::string_view::npos;
		});
	}

	/*
	** Encode valid callsign to base38 number
	*/
	std::uint64_t encodeCallsign(std::string_view call)
	{
		if (!validCallsign(call) || call.size() > 7) throw std::invalid_argument("Short callsign encoding supports 1-7 characters");
		std::uint64_t value = 0;
		for (const char c : call) value = value * 38 + alphabet.find(c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c);
		return value;
	}

	/*
	** Reverse base38 number to valid callsign
	*/
	std::string decodeCallsign(std::uint64_t value)
	{
		return decodeCallsign(value, 7);
	}

	std::string decodeCallsign(std::uint64_t value, int characters)
	{
		if (characters < 1 || characters > 7 || value >= base38Limit(characters)) return {};
		std::string call(static_cast<std::size_t>(characters), ' ');
		for (auto it = call.rbegin(); it != call.rend(); ++it)
		{
			*it = alphabet[value % 38];
			value /= 38;
		}
		return call;
	}

	/*
	** Pack message type and payload into the 62 information bits, rejecting values that do not fit
	*/
	std::uint64_t packetInfo(Packet packet)
	{
		if (packet.zeroPayloadBits < 0 || packet.zeroPayloadBits > maxZeroPayloadBits ||
			packet.payload > (payloadMask >> packet.zeroPayloadBits) || static_cast<unsigned>(packet.type) > 3)
		{
			throw std::invalid_argument("Invalid Brutus packet");
		}
		return (static_cast<std::uint64_t>(packet.type) << payloadBits) | (packet.payload << packet.zeroPayloadBits);
	}

	/*
	** Make the 156-bit systematic LDPC codeword: 62 information bits, 16 CRC bits, then 78 parity bits
	*/
	std::vector<int> encodeCodeword(Packet packet)
	{
		const auto info = packetInfo(packet);
		std::vector<int> code(codedBits, 0);
		for (int i = 0; i < infoBits; ++i)
		{
			code[i] = static_cast<int>((info >> (infoBits - 1 - i)) & 1);
		}
		const auto crc = crc16(info);
		for (int i = 0; i < 16; ++i)
		{
			code[infoBits + i] = (crc >> (15 - i)) & 1;
		}

		int parity = 0;
		const auto &checks = ldpcChecks();
		for (int j = 0; j < int(checks.size()); ++j)
		{
			for (int v : checks[j])
			{
				if (v < packetBits)
				{
					parity ^= code[v];
				}
			}
			code[packetBits + j] = parity;
		}
		return code;
	}

	int interleaveStride(int count)
	{
		for (int stride = 5; ; ++stride)
		{
			if (std::gcd(stride, count) == 1) return stride;
		}
	}

	/*
	** Codeword positions kept after shortening: the low zero-tail payload bits and their parity partners are omitted
	*/
	std::vector<int> retainedPositions(int zeroPayloadBits)
	{
		if (zeroPayloadBits < 0 || zeroPayloadBits > maxZeroPayloadBits) throw std::invalid_argument("Invalid shortening");
		const int systematic = packetBits - zeroPayloadBits;
		std::vector<int> positions;
		positions.reserve(2 * systematic);
		for (int i = 0; i < packetBits; ++i)
		{
			if (i < infoBits - zeroPayloadBits || i >= infoBits) positions.push_back(i);
		}
		for (int j = 0; j < systematic; ++j) positions.push_back(packetBits + j * packetBits / systematic);
		return positions;
	}

	/*
	** Encode a packet into its shortened, interleaved on-air codeword (156 - 2z bits)
	*/
	std::vector<int> encodeVariableCodeword(Packet packet)
	{
		const auto code = encodeCodeword(packet);
		const auto positions = retainedPositions(packet.zeroPayloadBits);
		const int count = int(positions.size());
		const int stride = interleaveStride(count);
		std::vector<int> output(positions.size());
		for (int i = 0; i < count; ++i) output[(i * stride) % count] = code[positions[i]];
		return output;
	}

	/*
	** Soft min-sum decoding of a full codeword (positive means bit 0), up to 60 iterations; returns hard bits once all checks pass
	*/
	std::optional<std::vector<int>> decodeLdpc(const std::vector<double> &channel)
	{
		const auto &checks = ldpcChecks();
		std::vector<double> total = channel;
		std::vector<int> hard(codedBits);
		std::vector<std::vector<double>> messages(checks.size());
		for (std::size_t c = 0; c < checks.size(); ++c)
		{
			messages[c].assign(checks[c].size(), 0.0);
		}

		for (int iteration = 0;; ++iteration)
		{
			for (int i = 0; i < codedBits; ++i)
			{
				hard[i] = total[i] < 0;
			}
			const bool good = std::all_of(checks.begin(), checks.end(), [&](const std::vector<int> &check)
			{
				int parity = 0;
				for (int v : check) parity ^= hard[v];
				return parity == 0;
			});
			if (good) return hard;
			if (iteration == 60) return std::nullopt;

			for (std::size_t c = 0; c < checks.size(); ++c)
			{
				const auto &variables = checks[c];
				auto &cv = messages[c];
				double least = std::numeric_limits<double>::max(), second = least;
				int at = -1, sign = 1;
				for (std::size_t i = 0; i < variables.size(); ++i)
				{
					const double ext = total[variables[i]] - cv[i], magnitude = std::abs(ext);
					if (ext < 0)
					{
						sign = -sign;
					}
					if (magnitude < least)
					{
						second = least;
						least = magnitude;
						at = int(i);
					}
					else
					{
						second = std::min(second, magnitude);
					}
				}
				for (std::size_t i = 0; i < variables.size(); ++i)
				{
					cv[i] = (total[variables[i]] - cv[i] < 0 ? -sign : sign) * 0.8 * (int(i) == at ? second : least);
				}
			}

			total = channel;
			for (std::size_t c = 0; c < checks.size(); ++c)
			{
				for (std::size_t i = 0; i < checks[c].size(); ++i)
				{
					total[checks[c][i]] += messages[c][i];
				}
			}
		}
	}

	/*
	** Reconstruct the known-zero tail, decode, then validate CRC and the zero tail before returning the logical packet
	*/
	std::optional<Packet> decodeVariableCodeword(std::span<const double> input, int zeroPayloadBits)
	{
		const auto positions = retainedPositions(zeroPayloadBits);
		if (input.size() != positions.size()) return std::nullopt;
		std::vector<double> channel(codedBits, 0.0);
		for (int i = infoBits - zeroPayloadBits; i < infoBits; ++i) channel[i] = 30;
		const int count = int(positions.size());
		const int stride = interleaveStride(count);
		for (int i = 0; i < count; ++i) channel[positions[i]] = input[(i * stride) % count];

		const auto hard = decodeLdpc(channel);
		if (!hard) return std::nullopt;

		std::uint64_t info = 0;
		for (int i = 0; i < infoBits; ++i) info = (info << 1) | static_cast<unsigned>((*hard)[i]);
		std::uint16_t crc = 0;
		for (int i = infoBits; i < packetBits; ++i) crc = static_cast<std::uint16_t>((crc << 1) | (*hard)[i]);

		const std::uint64_t wirePayload = info & payloadMask;
		const std::uint64_t lowMask = (1ULL << zeroPayloadBits) - 1;
		if (crc != crc16(info) || (wirePayload & lowMask) != 0) return std::nullopt;
		return Packet{static_cast<MessageType>(info >> payloadBits), wirePayload >> zeroPayloadBits, zeroPayloadBits};
	}


	/*
	** Map packet type and zero-tail length to a v6 frame kind (CQ, CALL, fragment, RPT, RPT+73 pair or 73 acknowledgement)
	*/
	FrameType Frame::kind() const
	{
		const auto payload = packet.payload;
		const int z = packet.zeroPayloadBits;
		if (z < 0 || z > maxZeroPayloadBits) return FrameType::unknown;
		switch (packet.type)
		{
			case MessageType::call:
			{
				if (z == extendedCallZeroBits)
				{
					const auto length = (payload >> 8) & 31;
					return ((payload >> 7) & 1) != 0 && length >= 8 && length <= 19 ? FrameType::call : FrameType::unknown;
				}
				const int n = base38LengthForBits(payloadBits - z - 8);
				return n && ((payload >> 7) & 1) == 0 && (payload >> 8) < base38Limit(n) ? FrameType::call : FrameType::unknown;
			}
			case MessageType::report:
				return z == reportZeroBits ? FrameType::report : FrameType::unknown;
			case MessageType::rogerReport:
				return z == pairZeroBits || z == ackZeroBits ? FrameType::rogerReport : FrameType::unknown;
			case MessageType::control:
			{
				const int fragmentLength = base38LengthForBits(payloadBits - z - 8);
				const auto subtype = payload & 7;
				if (fragmentLength && (subtype == 6 || subtype == 7 || subtype == 0) && (payload >> 8) < base38Limit(fragmentLength))
				{
					return FrameType::fragment;
				}
				if (((payload >> 2) & 7) != 1) return FrameType::unknown;
				const auto slot = payload >> 7;
				if (z == callsignDescriptorZeroBits && slot >= base38Limit(7))
				{
					const auto callSlot = slot - base38Limit(7);
					return slot < 2 * base38Limit(7) && (callSlot >> 5) <= 0xfffffff && (callSlot & 31) >= 8 && (callSlot & 31) <= 19 ? FrameType::cq : FrameType::unknown;
				}
				const int n = base38LengthForBits(payloadBits - z - 7);
				return n && slot < base38Limit(n) ? FrameType::cq : FrameType::unknown;
			}
		}
		return FrameType::unknown;
	}

	/*
	** Extract callsign from a CQ or CALL frame; fragmented callsigns are filled in by the channel
	*/
	std::string Frame::callsign() const
	{
		if (!reconstructedCallsign.empty()) return reconstructedCallsign;
		const auto frameKind = kind();
		if (frameKind == FrameType::call)
		{
			if (packet.zeroPayloadBits == extendedCallZeroBits) return {};
			const int n = base38LengthForBits(payloadBits - packet.zeroPayloadBits - 8);
			return n ? decodeCallsign(packet.payload >> 8, n) : std::string{};
		}
		if (frameKind == FrameType::cq)
		{
			const auto code = packet.payload >> 7;
			if (packet.zeroPayloadBits == callsignDescriptorZeroBits && code >= base38Limit(7)) return {};
			const int n = base38LengthForBits(payloadBits - packet.zeroPayloadBits - 7);
			return n ? decodeCallsign(code, n) : std::string{};
		}
		return {};
	}

	/*
	** Identify RPT+73 acknowledgements (payload bit 0 set)
	*/
	bool Frame::isSignoff() const
	{
		return kind() == FrameType::rogerReport && (packet.payload & 1ULL) != 0;
	}

	int Frame::airZeroPayloadBits() const
	{
		return packet.zeroPayloadBits - (locator ? locatorBits : 0);
	}


	/*
	** Build raised-cosine pulse-shaping coefficients for one symbol
	*/
	std::vector<double> detail::pulse(int sps)
	{
		const int half = 4 * sps;
		std::vector<double> result(2 * half + 1);
		const double a = rollOff;

		for (int i = -half; i <= half; ++i)
		{
			const double t = double(i) / sps;
			result[i + half] = i == 0 ? 1+a*(4/pi-1)
				 : std::abs(std::abs(t)-1/(4*a)) < 1e-10
				? a/std::sqrt(2.0)*((1+2/pi)*std::sin(pi/(4*a))+(1-2/pi)*std::cos(pi/(4*a)))
				: (std::sin(pi*t*(1-a))+4*a*t*std::cos(pi*t*(1+a)))/(pi*t*(1-(4*a*t)*(4*a*t)));
		}
		return result;
	}

	/*
	** Convert packet into modulated audio for transmission
	*/
	std::vector<float> modulate(Packet packet, Speed speed, double centerHz, double phase, double amplitude)
	{
		const int z = packet.zeroPayloadBits;
		const int n = transmittedBits(z);
		const int sps = symbolSamples(speed), count = frameSamples(speed, z), symbolCount = dataSymbols(z);
		const auto encoded = encodeVariableCodeword(packet);

		std::array<int, symbols> signs{};
		std::copy(preamble.begin(), preamble.end(), signs.begin());
		for (int p = 0; p < pilotCount; ++p)
		{
			signs[preambleLength + (p + 1) * n / pilotCount + p] = pilots[p];
		}

		int bit = 0;
		int pilot = 0;
		for (int k = preambleLength; k < symbolCount; ++k)
		{
			const int pilotAt = preambleLength + (pilot + 1) * n / pilotCount + pilot;
			if (pilot < pilotCount && k == pilotAt)
			{
				++pilot;
				continue;
			}
			signs[k] = encoded[bit++] == 0 ? 1 : -1;
		}

		static const auto pulses = []
		{
			std::array<std::vector<double>, speeds.size()> result;
			for (auto s : speeds)
			{
				result[static_cast<int>(s)] = detail::pulse(symbolSamples(s));
			}
			return result;
		}();
	
		const auto &shape = pulses[static_cast<int>(speed)];
		const int half = static_cast<int>(shape.size()) / 2;
		std::vector<float> audio(count);

		for (int k = 0; k < symbolCount; ++k)
		{
			const int center = k * sps + sps / 2;
			for (int i = std::max(0, center - half); i <= std::min(count - 1, center + half); ++i)
			{
				audio[i] += static_cast<float>(signs[k] * shape[i - center + half]);
			}
		}

		const double step = 2 * pi * centerHz / sampleRate;
		for (int i = 0; i < count; ++i)
		{
			audio[i] *= static_cast<float>(amplitude * std::cos(phase + i * step));
		}
		return audio;
	}
}

