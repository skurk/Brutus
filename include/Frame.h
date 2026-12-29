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

#include "Speed.h"
#include "MessageType.h"
#include "Packet.h"
#include "FrameType.h"

namespace Brutus
{
	struct Frame {
		Packet packet;
		Speed speed;
		int carrierHz;
		int snr;
		double endSeconds;
		int zeroPayloadBits{};
		std::string reconstructedCallsign;
		std::optional<int> locator{};
		[[nodiscard]] FrameType kind() const;
		[[nodiscard]] std::string callsign() const;
		[[nodiscard]] bool isSignoff() const;
		[[nodiscard]] int airZeroPayloadBits() const;
	};
}
