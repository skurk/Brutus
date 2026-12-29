#pragma once

namespace Brutus
{
    enum class MessageType : std::uint8_t
    {
        control,
        call,
        report,
        rogerReport
    };
}
