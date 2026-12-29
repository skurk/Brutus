#pragma once

#include <cstdint>
#include "MessageType.h"

namespace Brutus
{
    struct Packet
    {
        MessageType type;
        std::uint64_t payload;
        int zeroPayloadBits{};
        bool operator==(const Packet&) const = default;
    };
}
