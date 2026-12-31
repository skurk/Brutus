#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

#include "Receiver.h"
#include "ModemSettings.h"
#include "Channel.h"

namespace Brutus
{
	struct Receiver::State
	{
		std::optional<Speed> only;
		std::array<Channel, 4> channels{
			Channel(Speed::fast),
			Channel(Speed::normal),
			Channel(Speed::dx),
			Channel(Speed::deep)
		};
	};

	Receiver::Receiver(std::optional<Speed> onlySpeed) : state_(std::make_unique<State>())
	{
		state_->only = onlySpeed;
	}

	Receiver::~Receiver() = default;

	void Receiver::feed(std::span<const std::int16_t> input, const Callback &emitFrame)
	{
		for (std::size_t i = 0; i < state_->channels.size(); ++i)
		{
			if (state_->only && static_cast<std::size_t>(*state_->only) != i)
			{
				continue;
			}
			state_->channels[i].feed(input, emitFrame);
		}
	}
}
