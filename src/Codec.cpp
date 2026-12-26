#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <stdexcept>

#include "ModemSettings.h"
#include "DataBitsLookup.h"
#include "Frame.h"
#include "MessageType.h"

namespace Brutus
{
	constexpr int packetBits = 63;
	constexpr std::uint64_t payloadMask = (1ULL << 45) - 1;
	constexpr std::string_view alphabet = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ/";
	constexpr std::array<int, 7> base38Bits{6,11,16,21,27,32,37};
	constexpr double pi = std::numbers::pi;

	int base38LengthForBits(int bits)
	{
		for (int n = 1; n <= 7; ++n) if (base38Bits[n-1] == bits) return n;
		return 0;
	}

	std::uint64_t base38Limit(int characters)
	{
		std::uint64_t value = 1;
		for (int i = 0; i < characters; ++i) value *= 38;
		return value;
	}

	// LDPC encoders fixed connection pattern
	constexpr std::array<std::array<int, 4>, packetBits> edges
	{
		{
			{16,22,53,58}, {7,36,50,61},  {16,26,47,57}, {0,30,52,-1},  {1,24,45,-1},  {11,25,50,-1}, {0,-1,-1,-1},
			{6,19,40,-1},  {8,36,51,-1},  {21,37,50,-1}, {3,-1,-1,-1},  {20,22,-1,-1}, {15,29,59,-1}, {12,19,60,-1},
			{21,33,45,-1}, {37,39,42,-1}, {3,23,61,-1},  {5,16,41,-1},  {17,27,42,57}, {13,43,-1,-1}, {8,52,55,-1},
			{5,31,37,-1},  {2,43,46,-1},  {9,12,47,-1},  {28,44,-1,-1}, {15,18,35,-1}, {6,22,38,-1},  {13,31,49,54},
			{0,40,57,-1},  {7,18,43,58},  {20,32,46,-1}, {4,26,38,-1},  {10,32,-1,-1}, {1,34,61,-1},  {10,29,35,54},
			{28,29,39,58}, {3,32,55,-1},  {19,23,-1,-1}, {9,21,48,-1},  {14,52,53,-1}, {14,46,-1,-1}, {5,33,44,-1},
			{8,30,38,54},  {2,23,40,-1},  {6,24,53,-1},  {11,41,56,-1}, {2,49,62,-1},  {27,36,47,60}, {18,51,-1,-1},
			{9,34,59,-1},  {33,34,35,-1}, {20,48,51,60}, {1,14,48,62},  {10,28,56,-1}, {15,25,49,-1}, {12,17,-1,-1},
			{4,27,62,-1},  {17,30,39,-1}, {25,26,55,-1}, {4,11,42,-1},  {7,31,44,-1},  {13,24,41,-1}, {45,56,59,-1}
		}
	};

	struct Check
	{
		std::array<int, 6> indices{};
		int count{};
	};

    /*
    ** LDPC parity-check connections table
    */
	constexpr auto checks = []
	{
		std::array<Check, packetBits> result{};
		for (int row = 0; row < packetBits; ++row)
		{
			auto &check = result[row];
			check.indices[check.count++] = packetBits + row;

			if (row > 0)
			{
				check.indices[check.count++] = packetBits + row - 1;
			}

			for (int i : edges[row])
			{
				if (i >= 0)
				{
					check.indices[check.count++] = i;
				}
			}
		}
		return result;
	}();

    /*
    ** Compute CRC from polynominal 0x1021
    */
	std::uint16_t crc16(std::uint64_t info)
	{
		std::uint16_t crc = 0xffff;
		for (int bit = 46; bit >= 0; --bit)
		{
			const auto feedback = (crc >> 15) ^ ((info >> bit) & 1);
			crc = static_cast<std::uint16_t>((crc << 1) ^ (feedback != 0 ? 0x1021 : 0));
		}
		return crc;
	}

	constexpr int polarLength = 128;
	constexpr int polarListSize = 16;
	constexpr std::array<int, 2> punctures {0,1};

    /*
    ** Marks the two Polar code positions omitted from transmission
    */
	bool punctured(int index)
	{
		return index == punctures[0] || index == punctures[1];
	}

    /*
    ** Convert Gaussian reliability measure and its transformed value
    */
	double gaussianPhi(double mean)
	{
		if (mean <= 0)
		{
			return 1;
		}
		if (mean < 10)
		{
			return std::exp(-.4527 * std::pow(mean,.86) + .0218);
		}
		return std::clamp(std::sqrt(pi / mean) * std::exp(-mean / 4) * (1 - 10 / (7 * mean)),0.0,1.0);
	}

    /*
    ** Inverse converted Gaussian reliability measure and its transformed value
    */
	double gaussianPhiInverse(double value)
	{
		if (value >= 1)
		{
			return 0;
		}

		if (value <= 1e-14)
		{
			return 1000;
		}

		double lo=0, hi=1000;

		for (int i=0;i<64;++i)
		{
			const double mid = (lo+hi)/2;
			if (gaussianPhi(mid) > value)
			{
				lo = mid;
			}
			else
			{
				hi = mid;
			}
		}
		return (lo+hi)/2;
	}

    /*
    ** Use Gaussian Phis to estimate the reliability of each synthesized Polar bit-channel
    */
	std::vector<double> polarReliabilities(std::span<const double> channelMeans)
	{
		if (channelMeans.size() == 1)
		{
			return
			{
				channelMeans.front()
			};
		}

		const auto half = channelMeans.size()/2;
		std::vector<double> left(half),right(half);

		for (std::size_t i=0;i<half;++i)
		{
			const double a = gaussianPhi(channelMeans[i]);
			const double b = gaussianPhi(channelMeans[half+i]);
			left[i] = gaussianPhiInverse(a+b-a*b);
			right[i] = channelMeans[i]+channelMeans[half+i];
		}
		auto result = polarReliabilities(left);
		auto good = polarReliabilities(right);
		result.insert(result.end(),good.begin(),good.end());
		return result;
	}

	struct PolarDesign
	{
		std::array<bool,polarLength> information{};
		std::array<int,packetBits> positions{};
	};

    /*
    ** Choose the 63 most reliable positions and treat the rest as frozen bits
    */
	const PolarDesign &polarDesign()
	{
		static const auto design=[]
		{
			std::array<double,polarLength> means{};
			means.fill(1.0);

			for (const int index:punctures)
			{
				means[index] = 0;
			}

			const auto reliability = polarReliabilities(means);
			std::array<int,polarLength> order{};

			for (int i=0;i<polarLength;++i)
			{
				order[i] = i;
			}

			std::stable_sort(order.begin(),order.end(),[&](int a,int b)
			{
				return reliability[a]>reliability[b];
			});

			PolarDesign result;
			for (int i=0;i<packetBits;++i)
			{
				result.positions[i]=order[i];
			}

			std::sort(result.positions.begin(),result.positions.end());
			for (const int position:result.positions)
			{
				result.information[position] = true;
			}
			return result;
		}();
		return design;
	}

    /*
    ** Lists remaining positions
    */
	const std::array<int,codedBits> &polarTransmitPositions()
	{
		static const auto positions = []
		{
			std::array<int,codedBits> result{};
			int at = 0;
			for (int i=0;i<polarLength;++i)
			{
				if (!punctured(i))
				{
					result[at++] = i;
				}
			}
			return result;
		}();
		return positions;
	}

    /*
    ** Apply the Polar encoder’s XOR butterfly transform
    */
	void polarTransform(std::span<std::uint8_t> bits)
	{
		for (std::size_t width=1;width<bits.size();width*=2)
		{
			for (std::size_t base=0;base<bits.size();base+=2*width)
			{
				for (std::size_t i=0;i<width;++i)
				{
					bits[base+i]^=bits[base+width+i];
				}
			}
		}
	}

    /*
    ** Places packet bits in positions, transforms, punctures and interleave result
    */
	std::array<int,codedBits> encodePolarCodeword(Packet packet)
	{
		std::array<std::uint8_t,polarLength> u{};
		const auto word = encodePacket(packet);
		const auto &design = polarDesign();

		for (int i=0;i<packetBits;++i)
		{
			u[design.positions[i]] = static_cast<std::uint8_t>((word>>(62-i))&1);
		}

		auto encoded = u;
		polarTransform(encoded);
		std::array<int,codedBits> frame{};
		const auto &positions = polarTransmitPositions();

		for (int i=0;i<codedBits;++i)
		{
			frame[i*5%codedBits] = encoded[positions[i]];
		}
		return frame;
	}

    /*
    ** Combine two log-likelihood values for Polar decoding
    */
	double polarF(double a,double b)
	{
		const double product = std::tanh(a/2)*std::tanh(b/2);
		return 2*std::atanh(std::clamp(product,-1+1e-15,1-1e-15));
	}

    /*
    ** Cecursively calculate soft evidence for the next bit, using earlier bit decision
    */
	double syntheticLlr(std::span<const double> alpha,std::span<const std::uint8_t> prefix,int index)
	{
		if (alpha.size() == 1)
		{
			return alpha.front();
		}
		const auto half = alpha.size()/2;

		if (std::size_t(index) < half)
		{
			std::array<double,polarLength> left{};
			for (std::size_t i=0;i<half;++i)
			{
				left[i]=polarF(alpha[i],alpha[half+i]);
			}
			return syntheticLlr(std::span<const double>(left.data(),half),prefix.first(index),index);
		}
		std::array<std::uint8_t,polarLength> partial{};
		std::copy_n(prefix.begin(),half,partial.begin());
		polarTransform(std::span<std::uint8_t>(partial.data(),half));
		std::array<double,polarLength> right{};

		for (std::size_t i=0;i<half;++i)
		{
			right[i]=alpha[half+i]+(partial[i]?-alpha[i]:alpha[i]);
		}
		return syntheticLlr(std::span<const double>(right.data(),half),prefix.subspan(half,std::size_t(index)-half),index-static_cast<int>(half));
	}

    /*
    ** Store one candidate sequence and its accumulated likelihood metric
    */
	struct PolarPath
	{
		std::array<std::uint8_t,polarLength> bits{};
		double metric{};
	};

    /*
    ** Add penalty for choosing a bit given its soft evidence
    */
	double branchCost(double llr,std::uint8_t bit)
	{
		const double x = bit?llr:-llr;
		return std::max(0.0,x)+std::log1p(std::exp(-std::abs(x)));
	}

    /*
    ** List decoding: keep up to 16 candidate paths, ranked by metric, returns the first passing CRC
    */
	std::optional<Packet> decodePolarCodeword(std::span<const double,codedBits> input)
	{
		std::array<double,polarLength> channel{};
		const auto &positions = polarTransmitPositions();

		for (int i=0;i<codedBits;++i)
		{
			channel[positions[i]] = input[i*5%codedBits];
		}

		const auto &design = polarDesign();
		std::vector<PolarPath> paths(1);

		for (int bit=0;bit<polarLength;++bit)
		{
			std::vector<PolarPath> candidates;
			candidates.reserve(paths.size()*(design.information[bit]?2:1));

			for (const auto &path:paths)
			{
				const double llr = syntheticLlr(channel,std::span<const std::uint8_t>(path.bits.data(),bit),bit);
				const int branches = design.information[bit]?2:1;
				for (int value=0;value<branches;++value)
				{
					auto child = path;
					child.bits[bit] = static_cast<std::uint8_t>(value);
					child.metric += branchCost(llr,child.bits[bit]);
					candidates.push_back(std::move(child));
				}
			}
			if (candidates.size()>polarListSize)
			{
				std::partial_sort(candidates.begin(),candidates.begin()+polarListSize,candidates.end(),
					[](const PolarPath &a,const PolarPath &b){return a.metric<b.metric;});
				candidates.resize(polarListSize);
			}
			paths = std::move(candidates);
		}
		std::sort(paths.begin(),paths.end(),[](const PolarPath &a,const PolarPath &b){return a.metric<b.metric;});
		for (const auto &path:paths)
		{
			std::uint64_t word = 0;
			for (const int position:design.positions)
			{
				word = (word<<1)|path.bits[position];
			}

			if (const auto packet=decodePacket(word))
			{
				return packet;
			}
		}
		return std::nullopt;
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
		constexpr std::array<std::string_view, 10> names
		{
			"CQ", "CALL_NOW", "QSY", "DONE", "CALL", "RPT", "R_RPT", "ID", "FRAGMENT", "Unknown"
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
    ** Pack message type and payload with CRC appended
    */
	std::uint64_t encodePacket(Packet packet)
	{
		if (packet.zeroPayloadBits < 0 || packet.zeroPayloadBits > maxZeroPayloadBits ||
			packet.payload > (payloadMask >> packet.zeroPayloadBits) || static_cast<unsigned>(packet.type) > 3)
		{
			throw std::invalid_argument("Invalid Brutus packet");
		}
		const auto wirePayload = packet.payload << packet.zeroPayloadBits;
		const auto info = (static_cast<std::uint64_t>(packet.type) << 45) | wirePayload;
		return (info << 16) | crc16(info);
	}

    /*
    ** Check top bit and CRC, return no packet if validation fails.
    */
	std::optional<Packet> decodePacket(std::uint64_t word, int zeroPayloadBits)
	{
		if (zeroPayloadBits < 0 || zeroPayloadBits > maxZeroPayloadBits) return std::nullopt;
		const auto info = word >> 16;
		const auto wirePayload = info & payloadMask;
		const auto lowMask = zeroPayloadBits == 0 ? 0ULL : ((1ULL << zeroPayloadBits) - 1);
		if ((word >> 63) != 0 || static_cast<std::uint16_t>(word) != crc16(info) || (wirePayload & lowMask) != 0)
		{
			return std::nullopt;
		}
		return Packet{static_cast<MessageType>(info >> 45), wirePayload >> zeroPayloadBits, zeroPayloadBits};
	}

    /*
    ** Make 126-bit LDPC codeword, 63 packet bits with 63 parity bits.
    */
	std::array<int, codedBits> encodeLdpcRaw(Packet packet)
	{
		const auto word = encodePacket(packet);
		std::array<int, codedBits> code{};
		for (int i = 0; i < packetBits; ++i)
		{
			code[i] = static_cast<int>((word >> (62 - i)) & 1);
		}
		int parity = 0;
		for (int row = 0; row < packetBits; ++row)
		{
			for (int i : edges[row])
			{
				if (i >= 0)
				{
					parity ^= code[i];
				}
			}
			code[packetBits + row] = parity;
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

	std::vector<int> retainedPositions(int zeroPayloadBits)
	{
		if (zeroPayloadBits < 0 || zeroPayloadBits > maxZeroPayloadBits) throw std::invalid_argument("Invalid shortening");
		const int systematic = packetBits - zeroPayloadBits;
		std::vector<int> positions;
		positions.reserve(2 * systematic);
		for (int i = 0; i < packetBits; ++i)
		{
			if (i < 47 - zeroPayloadBits || i >= 47) positions.push_back(i);
		}
		for (int j = 0; j < systematic; ++j) positions.push_back(packetBits + j * packetBits / systematic);
		return positions;
	}

	std::vector<int> encodeVariableCodeword(Packet packet)
	{
		const auto raw = encodeLdpcRaw(packet);
		const auto positions = retainedPositions(packet.zeroPayloadBits);
		const int stride = interleaveStride(static_cast<int>(positions.size()));
		std::vector<int> output(positions.size());
		for (int i = 0; i < static_cast<int>(positions.size()); ++i) output[(i * stride) % positions.size()] = raw[positions[i]];
		return output;
	}

	std::array<int, shortCodedBits> encodeShortCodeword(Packet packet)
	{
		packet.zeroPayloadBits = 22;
		const auto variable = encodeVariableCodeword(packet);
		std::array<int, shortCodedBits> result{};
		std::copy(variable.begin(), variable.end(), result.begin());
		return result;
	}

    /*
    ** Encode a full frame using the chosen Polar or LDPC scheme and interleave it
    */
	std::array<int, codedBits> encodeCodeword(Packet packet, FecScheme scheme)
	{
		if (scheme == FecScheme::polar)
		{
			return encodePolarCodeword(packet);
		}
		const auto code = encodeLdpcRaw(packet);
		std::array<int, codedBits> frame{};
		for (int i = 0; i < codedBits; ++i)
		{
			frame[i * 5 % codedBits] = code[i];
		}
		return frame;
	}

    /*
    ** Runs soft-input min-sum decoding process (up to 60 iterations), then validate CRC
    */
	std::optional<Packet> decodeLdpcChannel(std::span<const double, codedBits> input, int zeroPayloadBits = 0)
	{
		std::array<double, codedBits> channel{}, total{};
		std::copy(input.begin(), input.end(), channel.begin());
		total = channel;

		std::array<int, codedBits> hard{};
		std::array<std::array<double, 6>, packetBits> messages{};

		for (int iteration = 0; iteration <= 60; ++iteration)
		{
			for (int i = 0; i < codedBits; ++i)
			{
				hard[i] = total[i] < 0;
			}
			const bool good = std::all_of(checks.begin(), checks.end(), [&](const Check &c)
			{
				int parity = 0;
				for (int i = 0; i < c.count; ++i) parity ^= hard[c.indices[i]];
				return parity == 0;
			});
			if (good)
			{
				std::uint64_t word = 0;
				for (int i = 0; i < packetBits; ++i)
				{
					word = (word << 1) | static_cast<unsigned>(hard[i]);
				}
				return decodePacket(word, zeroPayloadBits);
			}
			if (iteration == 60)
			{
				break;
			}
			for (int row = 0; row < packetBits; ++row)
			{
				const auto &c = checks[row];
				auto &cv = messages[row];
				double least = std::numeric_limits<double>::max(), second = least;
				int at = -1, sign = 1;
				for (int i = 0; i < c.count; ++i)
				{
					const double ext = total[c.indices[i]] - cv[i], magnitude = std::abs(ext);
					if (ext < 0)
					{
						sign = -sign;
					}
					if (magnitude < least)
					{
						second = least;
						least = magnitude;
						at = i;
					}
					else
					{
						second = std::min(second, magnitude);
					}
				}
				for (int i = 0; i < c.count; ++i)
				{
					cv[i] = (total[c.indices[i]] - cv[i] < 0 ? -sign : sign) * 0.8 * (i == at ? second : least);
				}
			}
			total = channel;
			for (int row = 0; row < packetBits; ++row)
			{
				for (int i = 0; i < checks[row].count; ++i)
				{
					total[checks[row].indices[i]] += messages[row][i];
				}
			}
		}
		return std::nullopt;
	}

    /*
    ** Reverse encodeCodeword path
    */
	std::optional<Packet> decodeCodeword(std::span<const double, codedBits> input, FecScheme scheme)
	{
		if (scheme == FecScheme::polar)
		{
			return decodePolarCodeword(input);
		}

		std::array<double, codedBits> channel{};
		for (int i = 0; i < codedBits; ++i)
		{
			channel[i] = input[i * 5 % codedBits];
		}
		return decodeLdpcChannel(channel);
	}

    /*
    ** Reconstruct shortened bits and decode a variable-length LDPC frame
    */
	std::optional<Packet> decodeVariableCodeword(std::span<const double> input, int zeroPayloadBits)
	{
		const auto positions = retainedPositions(zeroPayloadBits);
		if (input.size() != positions.size()) return std::nullopt;
		std::array<double, codedBits> channel{};
		for (int i = 47 - zeroPayloadBits; i <= 46; ++i) channel[i] = 30;
		const int stride = interleaveStride(static_cast<int>(positions.size()));
		for (int i = 0; i < static_cast<int>(positions.size()); ++i) channel[positions[i]] = input[(i * stride) % positions.size()];
		return decodeLdpcChannel(channel, zeroPayloadBits);
	}

	std::optional<Packet> decodeShortCodeword(std::span<const double, shortCodedBits> input)
	{
		return decodeVariableCodeword(input, 22);
	}

    /*
    ** Try both full-frame schemes and choose which one to decode
    */
	std::optional<Packet> decodeAnyCodeword(std::span<const double,codedBits> input)
	{
		const auto polar = decodeCodeword(input,FecScheme::polar);
		const auto ldpc = decodeCodeword(input,FecScheme::ldpc);
		if (!polar)
		{
			return ldpc;
		}
		if (!ldpc)
		{
			return polar;
		}
		const auto likelihood = [&](Packet packet,FecScheme scheme)
		{
			const auto encoded = encodeCodeword(packet,scheme);
			double metric = 0;
			for (int i=0;i<codedBits;++i)
			{
				metric += branchCost(input[i],static_cast<std::uint8_t>(encoded[i]));
			}
			return metric;
		};
		return likelihood(*polar,FecScheme::polar)<=likelihood(*ldpc,FecScheme::ldpc)?polar:ldpc;
	}

    /*
    ** Map packet type and and control subtype for FrameType
    */
	FrameType Frame::kind() const
	{
		const auto payload = packet.payload;
		if (packet.zeroPayloadBits < 0 || packet.zeroPayloadBits > maxZeroPayloadBits) return FrameType::unknown;
		switch (packet.type)
		{
			case MessageType::call:
				if (packet.zeroPayloadBits == 4 && ((payload >> 7) & 1) != 0)
					return ((payload >> 8) & 31) >= 8 && ((payload >> 8) & 31) <= 19 ? FrameType::call : FrameType::unknown;
				if (((payload >> 7) & 1) != 0) return FrameType::unknown;
				{
					const int n = base38LengthForBits(45 - packet.zeroPayloadBits - 8);
					return n && (payload >> 8) < base38Limit(n) ? FrameType::call : FrameType::unknown;
				}
			case MessageType::report:
				return packet.zeroPayloadBits == 21 ? FrameType::report : FrameType::unknown;
			case MessageType::rogerReport:
				return packet.zeroPayloadBits == 2 || packet.zeroPayloadBits == 0 ? FrameType::rogerReport : FrameType::unknown;
			case MessageType::control:
				if (packet.zeroPayloadBits == 0 || packet.zeroPayloadBits == 5 || packet.zeroPayloadBits == 10 || packet.zeroPayloadBits == 16 || packet.zeroPayloadBits == 21 || packet.zeroPayloadBits == 26 || packet.zeroPayloadBits == 31)
				{
					const int n = base38LengthForBits(45 - packet.zeroPayloadBits - 8);
					const auto subtype = int(payload & 7);
					return n && (subtype == 6 || subtype == 7 || (packet.zeroPayloadBits != 0 && subtype == 0)) && (payload >> 8) < base38Limit(n) ? FrameType::fragment : FrameType::unknown;
				}
				if (((payload >> 2) & 7) == 1)
				{
					const int n = base38LengthForBits(45 - packet.zeroPayloadBits - 7);
					const auto slot = payload >> 7;
					if (packet.zeroPayloadBits == 1 && slot >= base38Limit(7))
					{
						const auto callSlot = slot - base38Limit(7);
						return slot < 2 * base38Limit(7) && (callSlot >> 5) <= 0xfffffff && (callSlot & 31) >= 8 && (callSlot & 31) <= 19 ? FrameType::cq : FrameType::unknown;
					}
					return n && slot < base38Limit(n) ? FrameType::cq : FrameType::unknown;
				}
				switch ((payload >> 2) & 7) {
					case 2: return packet.zeroPayloadBits == 0 ? FrameType::callNow : FrameType::unknown;
					case 3: return packet.zeroPayloadBits == 0 ? FrameType::qsy : FrameType::unknown;
					case 4: return packet.zeroPayloadBits == 0 ? FrameType::done : FrameType::unknown;
					case 5: return packet.zeroPayloadBits == 0 ? FrameType::id : FrameType::unknown;
				}
			}
		return FrameType::unknown;
	}

    /*
    ** Extract callsign from CQ, CALL, or ID frames. For other types return empty string.
    */
	std::string Frame::callsign() const
	{
		const auto frameKind = kind();
		if (!reconstructedCallsign.empty()) return reconstructedCallsign;
		if (frameKind == FrameType::call)
		{
			if (packet.zeroPayloadBits == 4) return {};
			const int n = base38LengthForBits(45 - packet.zeroPayloadBits - 8);
			return n ? decodeCallsign(packet.payload >> 8, n) : std::string{};
		}
		if (frameKind == FrameType::cq)
		{
			const auto code = packet.payload >> 7;
			if (packet.zeroPayloadBits == 1 && code >= base38Limit(7)) return {};
			const int n = base38LengthForBits(45 - packet.zeroPayloadBits - 7);
			return n ? decodeCallsign(code, n) : std::string{};
		}
		if (frameKind == FrameType::id) return decodeCallsign((((packet.payload >> 5) & 0xFFFFFFFFFULL) << 2) | (packet.payload & 3));
		return {};
	}

    /*
    ** Identify RR on payloads marked 73
    */
	bool Frame::isSignoff() const
	{
		return kind() == FrameType::rogerReport && (packet.payload & 1ULL) != 0;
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
	std::vector<float> modulate(Packet packet, Speed speed, double centerHz, double phase, double amplitude, FecScheme scheme)
	{
		const int z = packet.zeroPayloadBits;
		const int n = transmittedBits(z);
		const int sps = symbolSamples(speed), count = frameSamples(speed, z), symbolCount = dataSymbols(z);
		std::vector<int> encoded;
		if (z > 0) encoded = encodeVariableCodeword(packet);
		else
		{
			const auto full = encodeCodeword(packet, scheme);
			encoded.assign(full.begin(), full.end());
		}

		std::array<int, symbols> signs{};
		std::copy(preamble.begin(), preamble.end(), signs.begin());
		for (int p = 0; p < pilotCount; ++p) signs[preambleLength + (p + 1) * n / pilotCount + p] = pilots[p];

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
