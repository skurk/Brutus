#pragma once

#include <cstdint>
#include <optional>
#include <QString>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Packet.h"
#include "Speed.h"
#include "EngineOutput.h"

namespace Brutus
{
	class Misc
	{
		public:
			Misc() = delete;

			static void notify(const EngineOutput &out, Update update);
			static int reportCaller(std::uint64_t payload);
			static int reportDx(std::uint64_t payload);
			static int hash12(std::uint32_t id);
			static int hash4(std::uint16_t id);
			static int dxHash(std::uint16_t id);
			static int snr5(int n);
			static int reportSnr(std::uint64_t payload);
			static int reportBatch(std::uint64_t payload);
			static int nominalWidth(Speed speed);
			static int report3(int snr);
			static int snr3(int n);
			static std::uint64_t field(std::uint64_t value, int shift);
			static std::uint64_t ackPayload(std::uint32_t caller,std::uint16_t dx,int batch);
			static std::uint32_t ackCaller(std::uint64_t payload);
			static Speed replySpeed(int snr,Speed cqSpeed);
			static std::uint64_t cqPayload(std::string_view call,int batch,int width);
			static Packet cqPacket(std::string_view call,int batch,int width);
			static Packet callPacket(std::string_view call,int snr,int dxHash,int batch);
			static std::vector<Packet> fragmentPackets(std::string_view call);
			static Packet reportPacket(std::uint32_t caller,std::uint16_t dx,int snr,int batch,bool retry);
			static Packet ackPacket(std::uint32_t caller,std::uint16_t dx,int batch,bool signoff = false);
			static int ackDx(std::uint64_t payload);
			static int ackBatch(std::uint64_t payload);
			static bool ackSignoff(std::uint64_t payload);
			static int report5(int snr);
			static std::uint64_t reportPayload(std::uint32_t caller,std::uint16_t dx,int snr,int batch);
			static int cqWidth(std::uint64_t payload);
			static std::uint32_t stationId(std::string_view call);
			static int callSpacing(Speed speed);
			static std::pair<int,int> cqCenterLimits(int width);
			static std::pair<int,int> cqBounds(int center,int width);
			static QString text(std::string_view s);
			static std::optional<int> encodeLocator(std::string_view grid);
			static std::string decodeLocator(int value);
			static bool canCarryLocator(std::string_view call);
			static Packet withLocator(const Packet &logical, int locator);
			static std::pair<Packet, std::optional<int>> splitLocator(const Packet &wire);
			static int callZeroBits(int length);

			static constexpr int maxCallers = 27;
			static constexpr double guard = .25;
			static constexpr double slack = .5;
			static constexpr double latency = .25;

			static constexpr int capacity = 8;
			static constexpr int retries = 3;
			static constexpr int batch = 0;
			static constexpr int batchSequence = 0;

			static constexpr int simultaneousSpan = 500;
			static constexpr int replyTolerance = 75;
			static constexpr int widths[4]
			{
				500,
				1000,
				1700,
				2400
			};

			static const std::uint64_t callsignPeriod = 114415582592ULL;
	};
}
